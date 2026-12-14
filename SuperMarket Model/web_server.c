/*
 * web_server.c - multi-threaded local HTTP server & app-window launcher
 *
 * Serves static website assets from web/ and exposes JSON REST endpoints
 * connected directly to the C linked-list inventory, billing, reports,
 * and user authentication modules.
 */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "web_server.h"
#include "auth.h"
#include "billing.h"
#include "file_io.h"
#include "report.h"
#include "utils.h"

#define MAX_REQ_BYTES        (256 * 1024)
#define SSE_CLOSE_GRACE_MS   5000UL

typedef struct {
    int loggedIn;
    char username[AUTH_NAME_LEN];
    Role role;
} ServerSession;

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} JsonBuf;

typedef struct {
    Product **head;
    const char *productsFile;
    ServerSession sess;
    CRITICAL_SECTION lock;
    volatile LONG shouldStop;
    volatile LONG sseClients;
    volatile LONG hadSseClient;
    volatile DWORD lastSseDisconnectTick;
    volatile LONG activeWorkers;
} ServerCtx;

typedef struct {
    SOCKET client;
    ServerCtx *ctx;
} WorkerArgs;

/* ---------------- dynamic string buffer ---------------- */

static void jbInit(JsonBuf *jb)
{
    jb->cap = 1024;
    jb->len = 0;
    jb->data = malloc(jb->cap);
    if (jb->data)
        jb->data[0] = '\0';
}

static void jbFree(JsonBuf *jb)
{
    free(jb->data);
    jb->data = NULL;
    jb->len = 0;
    jb->cap = 0;
}

static int jbEnsure(JsonBuf *jb, size_t extra)
{
    if (!jb->data) return 0;
    if (jb->len + extra + 1 <= jb->cap) return 1;
    size_t newCap = jb->cap * 2;
    while (newCap < jb->len + extra + 1)
        newCap *= 2;
    char *p = realloc(jb->data, newCap);
    if (!p) return 0;
    jb->data = p;
    jb->cap = newCap;
    return 1;
}

static void jbAppendN(JsonBuf *jb, const char *s, size_t n)
{
    if (!jbEnsure(jb, n)) return;
    memcpy(jb->data + jb->len, s, n);
    jb->len += n;
    jb->data[jb->len] = '\0';
}

static void jbAppend(JsonBuf *jb, const char *s)
{
    if (s) jbAppendN(jb, s, strlen(s));
}

static void jbPrintf(JsonBuf *jb, const char *fmt, ...)
{
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n < sizeof tmp) {
        jbAppendN(jb, tmp, (size_t)n);
    } else {
        char *big = malloc((size_t)n + 1);
        if (!big) return;
        va_start(ap, fmt);
        vsnprintf(big, (size_t)n + 1, fmt, ap);
        va_end(ap);
        jbAppendN(jb, big, (size_t)n);
        free(big);
    }
}

static void jbAppendJsonStr(JsonBuf *jb, const char *s)
{
    jbAppendN(jb, "\"", 1);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            unsigned char c = *p;
            if (c == '"')       jbAppend(jb, "\\\"");
            else if (c == '\\') jbAppend(jb, "\\\\");
            else if (c == '\n') jbAppend(jb, "\\n");
            else if (c == '\r') jbAppend(jb, "\\r");
            else if (c == '\t') jbAppend(jb, "\\t");
            else if (c < 0x20)  jbPrintf(jb, "\\u%04x", (unsigned)c);
            else                jbAppendN(jb, (const char *)&c, 1);
        }
    }
    jbAppendN(jb, "\"", 1);
}

/* ---------------- minimal safe JSON parser ---------------- */

static const char *skipWs(const char *p)
{
    while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
        p++;
    return p;
}

static const char *skipJsonString(const char *p)
{
    if (*p != '"') return p;
    p++;
    while (*p) {
        if (*p == '\\' && p[1]) {
            p += 2;
        } else if (*p == '"') {
            return p + 1;
        } else {
            p++;
        }
    }
    return p;
}

static const char *skipJsonValue(const char *p)
{
    p = skipWs(p);
    if (*p == '"') return skipJsonString(p);
    if (*p == '{' || *p == '[') {
        char open = *p;
        char close = (open == '{') ? '}' : ']';
        int depth = 0;
        while (*p) {
            if (*p == '"') {
                p = skipJsonString(p);
                continue;
            }
            if (*p == open) depth++;
            else if (*p == close && --depth == 0) return p + 1;
            p++;
        }
        return p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']' && !isspace((unsigned char)*p))
        p++;
    return p;
}

static const char *jsonFindKey(const char *obj, const char *key)
{
    if (!obj) return NULL;
    const char *p = skipWs(obj);
    if (*p != '{') return NULL;
    p++;
    size_t keyLen = strlen(key);

    while (*p) {
        p = skipWs(p);
        if (*p == '}') return NULL;
        if (*p == ',') {
            p++;
            continue;
        }
        if (*p != '"') return NULL;

        const char *kStart = p + 1;
        const char *kEnd = skipJsonString(p);
        size_t len = (kEnd > kStart && *(kEnd - 1) == '"') ? (size_t)(kEnd - 1 - kStart) : 0;

        p = skipWs(kEnd);
        if (*p != ':') return NULL;
        p = skipWs(p + 1);

        if (len == keyLen && strncmp(kStart, key, keyLen) == 0)
            return p;

        p = skipJsonValue(p);
    }
    return NULL;
}

static int jsonGetString(const char *obj, const char *key, char *out, size_t outSize)
{
    if (!out || outSize == 0) return 0;
    out[0] = '\0';
    const char *v = jsonFindKey(obj, key);
    if (!v || *v != '"') return 0;

    v++;
    size_t i = 0;
    while (*v && *v != '"') {
        char ch;
        if (*v == '\\' && v[1]) {
            v++;
            if (*v == 'n') ch = '\n';
            else if (*v == 'r') ch = '\r';
            else if (*v == 't') ch = '\t';
            else ch = *v;
        } else {
            ch = *v;
        }
        if (i + 1 < outSize)
            out[i++] = ch;
        v++;
    }
    out[i] = '\0';
    return 1;
}

static int jsonGetDouble(const char *obj, const char *key, double *out)
{
    const char *v = jsonFindKey(obj, key);
    if (!v) return 0;
    if (*v == '"') v++;
    char *end = NULL;
    double val = strtod(v, &end);
    if (end == v) return 0;
    *out = val;
    return 1;
}

static int jsonGetInt(const char *obj, const char *key, int *out)
{
    const char *v = jsonFindKey(obj, key);
    if (!v) return 0;
    if (*v == '"') v++;
    char *end = NULL;
    long val = strtol(v, &end, 10);
    if (end == v) return 0;
    *out = (int)val;
    return 1;
}

static int jsonGetBillingItems(const char *obj, BillingLineInput *items, int maxItems)
{
    const char *v = jsonFindKey(obj, "items");
    if (!v || *v != '[') return -1;
    v++;
    int count = 0;
    while (*v) {
        v = skipWs(v);
        if (*v == ']') break;
        if (*v == ',') {
            v++;
            continue;
        }
        if (*v != '{') return -1;
        const char *objEnd = skipJsonValue(v);
        if (count < maxItems) {
            int id = 0, qty = 0;
            if (!jsonGetInt(v, "id", &id) || !jsonGetInt(v, "qty", &qty))
                return -1;
            items[count].id = id;
            items[count].qty = qty;
            count++;
        }
        v = objEnd;
    }
    return count;
}

/* ---------------- HTTP & URL helpers ---------------- */

static int hexVal(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void urlDecode(const char *src, char *dst, size_t dstSize)
{
    size_t i = 0;
    while (*src && i + 1 < dstSize) {
        if (*src == '+') {
            dst[i++] = ' ';
            src++;
        } else if (*src == '%' && hexVal(src[1]) >= 0 && hexVal(src[2]) >= 0) {
            dst[i++] = (char)((hexVal(src[1]) << 4) | hexVal(src[2]));
            src += 3;
        } else {
            dst[i++] = *src++;
        }
    }
    dst[i] = '\0';
}

static void getQueryParam(const char *query, const char *name, char *out, size_t outSize)
{
    out[0] = '\0';
    if (!query || !*query) return;

    size_t nameLen = strlen(name);
    const char *p = query;
    while (*p) {
        const char *amp = strchr(p, '&');
        size_t segLen = amp ? (size_t)(amp - p) : strlen(p);
        const char *eq = memchr(p, '=', segLen);
        if (eq) {
            size_t kLen = (size_t)(eq - p);
            if (kLen == nameLen && strncmp(p, name, nameLen) == 0) {
                size_t vLen = segLen - kLen - 1;
                char encoded[256];
                if (vLen >= sizeof encoded) vLen = sizeof encoded - 1;
                memcpy(encoded, eq + 1, vLen);
                encoded[vLen] = '\0';
                urlDecode(encoded, out, outSize);
                return;
            }
        }
        if (!amp) break;
        p = amp + 1;
    }
}

static int parseContentLength(const char *headers, const char *headersEnd)
{
    const char *line = headers;
    while (line < headersEnd) {
        const char *eol = strstr(line, "\r\n");
        if (!eol || eol > headersEnd) break;
        size_t len = (size_t)(eol - line);
        if (len >= 15 && _strnicmp(line, "Content-Length:", 15) == 0) {
            int val = atoi(line + 15);
            return val > 0 ? val : 0;
        }
        line = eol + 2;
    }
    return 0;
}

static int sendAll(SOCKET s, const char *buf, size_t len)
{
    size_t sent = 0;
    while (sent < len) {
        int chunk = (int)((len - sent) > 65536 ? 65536 : (len - sent));
        int n = send(s, buf + sent, chunk, 0);
        if (n <= 0) return 0;
        sent += (size_t)n;
    }
    return 1;
}

static void sendResponse(SOCKET s, int status, const char *statusText,
                         const char *contentType, const char *body, size_t bodyLen)
{
    char hdr[512];
    int hLen = snprintf(hdr, sizeof hdr,
                        "HTTP/1.1 %d %s\r\n"
                        "Content-Type: %s\r\n"
                        "Content-Length: %lu\r\n"
                        "Cache-Control: no-store\r\n"
                        "Connection: close\r\n\r\n",
                        status, statusText, contentType, (unsigned long)bodyLen);
    if (hLen > 0)
        sendAll(s, hdr, (size_t)hLen);
    if (body && bodyLen > 0)
        sendAll(s, body, bodyLen);
}

static void sendJson(SOCKET s, int status, const char *statusText, const char *json)
{
    sendResponse(s, status, statusText, "application/json; charset=utf-8",
                 json, strlen(json));
}

static void sendJsonError(SOCKET s, int status, const char *statusText, const char *msg)
{
    JsonBuf jb;
    jbInit(&jb);
    jbAppend(&jb, "{\"ok\":false,\"error\":");
    jbAppendJsonStr(&jb, msg);
    jbAppend(&jb, "}");
    sendJson(s, status, statusText, jb.data ? jb.data : "{\"ok\":false}");
    jbFree(&jb);
}

static const char *roleToStr(Role r)
{
    if (r == ROLE_ADMIN) return "Admin";
    if (r == ROLE_CASHIER) return "Cashier";
    return "None";
}

static int requireLogin(SOCKET s, const ServerSession *sess)
{
    if (!sess->loggedIn) {
        sendJsonError(s, 401, "Unauthorized", "Please sign in first.");
        return 0;
    }
    return 1;
}

static int requireAdmin(SOCKET s, const ServerSession *sess)
{
    if (!requireLogin(s, sess)) return 0;
    if (sess->role != ROLE_ADMIN) {
        sendJsonError(s, 403, "Forbidden", "Admin privileges required.");
        return 0;
    }
    return 1;
}

/* ---------------- static file serving ---------------- */

static const char *mimeTypeFor(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    if (strcmp(dot, ".html") == 0) return "text/html; charset=utf-8";
    if (strcmp(dot, ".css") == 0)  return "text/css; charset=utf-8";
    if (strcmp(dot, ".js") == 0)   return "application/javascript; charset=utf-8";
    if (strcmp(dot, ".svg") == 0)  return "image/svg+xml";
    if (strcmp(dot, ".json") == 0) return "application/json; charset=utf-8";
    return "application/octet-stream";
}

static int serveStaticFile(SOCKET s, const char *urlPath)
{
    const char *rel = urlPath;
    if (strcmp(rel, "/") == 0)
        rel = "/index.html";
    if (rel[0] == '/')
        rel++;

    if (strstr(rel, "..") != NULL || strchr(rel, '\\') != NULL) {
        sendJsonError(s, 400, "Bad Request", "Invalid path.");
        return 1;
    }

    char fsPath[520];
    snprintf(fsPath, sizeof fsPath, "web/%s", rel);

    FILE *fp = fopen(fsPath, "rb");
    if (!fp) {
        const char *notFound = "Not Found";
        sendResponse(s, 404, "Not Found", "text/plain; charset=utf-8",
                     notFound, strlen(notFound));
        return 1;
    }

    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 0 || sz > 2 * 1024 * 1024) {
        fclose(fp);
        sendJsonError(s, 500, "Internal Server Error", "Invalid static file size.");
        return 1;
    }

    char *buf = malloc((size_t)sz + 1);
    if (!buf) {
        fclose(fp);
        sendJsonError(s, 500, "Internal Server Error", "Out of memory.");
        return 1;
    }

    size_t readN = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    sendResponse(s, 200, "OK", mimeTypeFor(fsPath), buf, readN);
    free(buf);
    return 1;
}

/* ---------------- SSE stream for reliable window lifecycle ---------------- */

static void handleSseEvents(SOCKET s, ServerCtx *ctx)
{
    const char *hdr =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/event-stream; charset=utf-8\r\n"
        "Cache-Control: no-cache\r\n"
        "Connection: close\r\n\r\n"
        ": connected\n\n";

    if (!sendAll(s, hdr, strlen(hdr)))
        return;

    InterlockedIncrement(&ctx->sseClients);
    InterlockedExchange(&ctx->hadSseClient, 1);

    while (!ctx->shouldStop) {
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(s, &readSet);

        struct timeval tv;
        tv.tv_sec = 2;
        tv.tv_usec = 0;

        int r = select(0, &readSet, NULL, NULL, &tv);
        if (r > 0 && FD_ISSET(s, &readSet)) {
            char tmp[64];
            int n = recv(s, tmp, sizeof tmp, 0);
            if (n <= 0)
                break; /* client closed socket */
        } else if (r < 0) {
            break;
        }

        if (!sendAll(s, ": ping\n\n", 8))
            break;
    }

    ctx->lastSseDisconnectTick = GetTickCount();
    InterlockedDecrement(&ctx->sseClients);
}

/* ---------------- JSON serialization helpers ---------------- */

static void appendProductJson(JsonBuf *jb, const Product *p, const char *today)
{
    int expired = (strcmp(p->expiry, today) < 0);
    jbPrintf(jb, "{\"id\":%d,\"name\":", p->id);
    jbAppendJsonStr(jb, p->name);
    jbAppend(jb, ",\"category\":");
    jbAppendJsonStr(jb, p->category);
    jbPrintf(jb, ",\"price\":%.2f,\"quantity\":%d,\"expiry\":", (double)p->price, p->quantity);
    jbAppendJsonStr(jb, p->expiry);
    jbPrintf(jb, ",\"expired\":%s}", expired ? "true" : "false");
}

static void appendBillingJson(JsonBuf *jb, const BillingResult *r)
{
    jbAppend(jb, "{\"ok\":true,\"receiptNo\":");
    jbPrintf(jb, "%d,\"date\":", r->receiptNo);
    jbAppendJsonStr(jb, r->date);
    jbAppend(jb, ",\"cashier\":");
    jbAppendJsonStr(jb, r->cashier);
    jbPrintf(jb, ",\"subtotal\":%.2f,\"discount\":%.2f,\"vat\":%.2f,"
                 "\"total\":%.2f,\"paid\":%.2f,\"change\":%.2f,\"items\":[",
             r->subtotal, r->discount, r->vat, r->total, r->paid, r->change);
    for (int i = 0; i < r->lineCount; i++) {
        if (i > 0) jbAppend(jb, ",");
        jbPrintf(jb, "{\"id\":%d,\"name\":", r->lines[i].id);
        jbAppendJsonStr(jb, r->lines[i].name);
        jbPrintf(jb, ",\"unitPrice\":%.2f,\"qty\":%d,\"lineTotal\":%.2f}",
                 (double)r->lines[i].unitPrice, r->lines[i].qty, r->lines[i].lineTotal);
    }
    jbAppend(jb, "]}");
}

/* ---------------- API handlers (caller holds ctx->lock) ---------------- */

static void handleSessionGet(SOCKET s, const ServerSession *sess)
{
    char today[11];
    getCurrentDate(today);
    JsonBuf jb;
    jbInit(&jb);
    jbPrintf(&jb, "{\"loggedIn\":%s,\"username\":", sess->loggedIn ? "true" : "false");
    jbAppendJsonStr(&jb, sess->loggedIn ? sess->username : "");
    jbAppend(&jb, ",\"role\":");
    jbAppendJsonStr(&jb, roleToStr(sess->role));
    jbPrintf(&jb, ",\"firstRun\":%s,\"today\":", authIsFirstRun() ? "true" : "false");
    jbAppendJsonStr(&jb, today);
    jbAppend(&jb, "}");
    sendJson(s, 200, "OK", jb.data);
    jbFree(&jb);
}

static void handleLogin(SOCKET s, const char *body, ServerSession *sess)
{
    char user[64], pass[64], resolved[AUTH_NAME_LEN];
    if (!jsonGetString(body, "username", user, sizeof user) ||
        !jsonGetString(body, "password", pass, sizeof pass)) {
        sendJsonError(s, 400, "Bad Request", "Username and password are required.");
        return;
    }

    Role r = authVerify(user, pass, resolved, (int)sizeof resolved);
    if (r == ROLE_NONE) {
        sendJsonError(s, 401, "Unauthorized", "Invalid username or password.");
        return;
    }

    sess->loggedIn = 1;
    snprintf(sess->username, sizeof sess->username, "%s", resolved);
    sess->role = r;
    handleSessionGet(s, sess);
}

static void handleDashboard(SOCKET s, Product *head)
{
    char today[11];
    getCurrentDate(today);

    int totalProducts = 0, totalUnits = 0, lowStock = 0, outOfStock = 0, expired = 0, expSoon = 0;
    double stockValue = 0.0;

    for (const Product *p = head; p; p = p->next) {
        totalProducts++;
        totalUnits += p->quantity;
        stockValue += (double)p->price * p->quantity;
        if (p->quantity == 0) outOfStock++;
        if (p->quantity <= 10) lowStock++;
        long days = 0;
        if (reportDaysUntil(p->expiry, &days)) {
            if (days < 0) expired++;
            else if (days <= 30) expSoon++;
        }
    }

    static DaySummary todaySummary;
    char err[64] = "";
    reportGetDailySales(today, &todaySummary, err, sizeof err);

    JsonBuf jb;
    jbInit(&jb);
    jbPrintf(&jb,
             "{\"totalProducts\":%d,\"totalUnits\":%d,\"stockValue\":%.2f,"
             "\"lowStock\":%d,\"outOfStock\":%d,\"expired\":%d,\"expiringSoon\":%d,"
             "\"todaySales\":%.2f,\"todayReceipts\":%d,\"todayItemsSold\":%d,\"today\":",
             totalProducts, totalUnits, stockValue,
             lowStock, outOfStock, expired, expSoon,
             todaySummary.total, todaySummary.receipts, todaySummary.items);
    jbAppendJsonStr(&jb, today);
    jbAppend(&jb, "}");
    sendJson(s, 200, "OK", jb.data);
    jbFree(&jb);
}

static void handleProductsGet(SOCKET s, Product **head, const char *query)
{
    char q[64], sortStr[32];
    getQueryParam(query, "q", q, sizeof q);
    getQueryParam(query, "sort", sortStr, sizeof sortStr);

    if (strcmp(sortStr, "name") == 0)          sortProducts(head, SORT_BY_NAME);
    else if (strcmp(sortStr, "price") == 0)    sortProducts(head, SORT_BY_PRICE);
    else if (strcmp(sortStr, "quantity") == 0) sortProducts(head, SORT_BY_QUANTITY);
    else if (strcmp(sortStr, "id") == 0)       sortProducts(head, SORT_BY_ID);

    char today[11];
    getCurrentDate(today);

    JsonBuf jb;
    jbInit(&jb);
    jbAppend(&jb, "{\"products\":[");
    int first = 1;
    for (const Product *p = *head; p; p = p->next) {
        if (!productMatchesQuery(p, q))
            continue;
        if (!first) jbAppend(&jb, ",");
        appendProductJson(&jb, p, today);
        first = 0;
    }
    jbAppend(&jb, "]}");
    sendJson(s, 200, "OK", jb.data);
    jbFree(&jb);
}

static void handleProductCreate(SOCKET s, Product **head, const char *productsFile, const char *body)
{
    int id = 0, quantity = -1;
    double price = 0.0;
    char name[50], category[30], expiry[16], err[160];

    if (!jsonGetInt(body, "id", &id) ||
        !jsonGetString(body, "name", name, sizeof name) ||
        !jsonGetString(body, "category", category, sizeof category) ||
        !jsonGetDouble(body, "price", &price) ||
        !jsonGetInt(body, "quantity", &quantity) ||
        !jsonGetString(body, "expiry", expiry, sizeof expiry)) {
        sendJsonError(s, 400, "Bad Request", "Missing or invalid product fields.");
        return;
    }

    if (!productAddData(head, id, name, category, (float)price, quantity, expiry, err, sizeof err)) {
        sendJsonError(s, 400, "Bad Request", err);
        return;
    }
    saveProducts(*head, productsFile);

    char today[11];
    getCurrentDate(today);
    Product *created = searchById(*head, id);
    JsonBuf jb;
    jbInit(&jb);
    jbAppend(&jb, "{\"ok\":true,\"product\":");
    appendProductJson(&jb, created, today);
    jbAppend(&jb, "}");
    sendJson(s, 201, "Created", jb.data);
    jbFree(&jb);
}

static void handleProductUpdate(SOCKET s, Product *head, const char *productsFile,
                                int id, const char *body)
{
    int quantity = -1;
    double price = 0.0;
    char name[50], category[30], expiry[16], err[160];

    if (!jsonGetString(body, "name", name, sizeof name) ||
        !jsonGetString(body, "category", category, sizeof category) ||
        !jsonGetDouble(body, "price", &price) ||
        !jsonGetInt(body, "quantity", &quantity) ||
        !jsonGetString(body, "expiry", expiry, sizeof expiry)) {
        sendJsonError(s, 400, "Bad Request", "Missing or invalid product fields.");
        return;
    }

    if (!productUpdateData(head, id, name, category, (float)price, quantity, expiry, err, sizeof err)) {
        sendJsonError(s, 400, "Bad Request", err);
        return;
    }
    saveProducts(head, productsFile);

    char today[11];
    getCurrentDate(today);
    Product *updated = searchById(head, id);
    JsonBuf jb;
    jbInit(&jb);
    jbAppend(&jb, "{\"ok\":true,\"product\":");
    appendProductJson(&jb, updated, today);
    jbAppend(&jb, "}");
    sendJson(s, 200, "OK", jb.data);
    jbFree(&jb);
}

static void handleProductDelete(SOCKET s, Product **head, const char *productsFile, int id)
{
    char err[160];
    if (!productDeleteById(head, id, err, sizeof err)) {
        sendJsonError(s, 404, "Not Found", err);
        return;
    }
    saveProducts(*head, productsFile);
    sendJson(s, 200, "OK", "{\"ok\":true}");
}

static void handleBilling(SOCKET s, Product *head, const char *productsFile,
                          const char *cashier, const char *body, int isCheckout)
{
    BillingLineInput inputs[BILLING_MAX_CART];
    int count = jsonGetBillingItems(body, inputs, BILLING_MAX_CART);
    if (count < 0) {
        sendJsonError(s, 400, "Bad Request", "Invalid cart items.");
        return;
    }

    BillingResult res;
    char err[192];
    if (!isCheckout) {
        if (!billingPreview(head, inputs, count, &res, err, sizeof err)) {
            sendJsonError(s, 400, "Bad Request", err);
            return;
        }
    } else {
        double paid = 0.0;
        if (!jsonGetDouble(body, "paid", &paid)) {
            sendJsonError(s, 400, "Bad Request", "Enter amount paid by customer.");
            return;
        }
        if (!billingCheckout(head, cashier, inputs, count, paid, &res, err, sizeof err)) {
            sendJsonError(s, 400, "Bad Request", err);
            return;
        }
        saveProducts(head, productsFile);
    }

    JsonBuf jb;
    jbInit(&jb);
    appendBillingJson(&jb, &res);
    sendJson(s, 200, "OK", jb.data);
    jbFree(&jb);
}

static void handleLowStockReport(SOCKET s, const Product *head, const char *query)
{
    char threshStr[24];
    getQueryParam(query, "threshold", threshStr, sizeof threshStr);
    int threshold = threshStr[0] ? atoi(threshStr) : 10;
    if (threshold < 0) threshold = 0;

    char today[11];
    getCurrentDate(today);

    JsonBuf jb;
    jbInit(&jb);
    jbPrintf(&jb, "{\"threshold\":%d,\"items\":[", threshold);
    int first = 1;
    for (const Product *p = head; p; p = p->next) {
        if (p->quantity > threshold) continue;
        if (!first) jbAppend(&jb, ",");
        appendProductJson(&jb, p, today);
        first = 0;
    }
    jbAppend(&jb, "]}");
    sendJson(s, 200, "OK", jb.data);
    jbFree(&jb);
}

static void handleExpiryReport(SOCKET s, const Product *head, const char *query)
{
    char daysStr[24];
    getQueryParam(query, "days", daysStr, sizeof daysStr);
    int daysAhead = daysStr[0] ? atoi(daysStr) : 30;
    if (daysAhead < 0) daysAhead = 0;

    JsonBuf jb;
    jbInit(&jb);
    jbPrintf(&jb, "{\"daysAhead\":%d,\"expired\":[", daysAhead);

    int first = 1;
    for (const Product *p = head; p; p = p->next) {
        long days = 0;
        if (reportDaysUntil(p->expiry, &days) && days < 0) {
            if (!first) jbAppend(&jb, ",");
            jbPrintf(&jb, "{\"id\":%d,\"name\":", p->id);
            jbAppendJsonStr(&jb, p->name);
            jbPrintf(&jb, ",\"quantity\":%d,\"expiry\":", p->quantity);
            jbAppendJsonStr(&jb, p->expiry);
            jbPrintf(&jb, ",\"days\":%ld}", days);
            first = 0;
        }
    }

    jbAppend(&jb, "],\"expiringSoon\":[");
    first = 1;
    for (const Product *p = head; p; p = p->next) {
        long days = 0;
        if (reportDaysUntil(p->expiry, &days) && days >= 0 && days <= daysAhead) {
            if (!first) jbAppend(&jb, ",");
            jbPrintf(&jb, "{\"id\":%d,\"name\":", p->id);
            jbAppendJsonStr(&jb, p->name);
            jbPrintf(&jb, ",\"quantity\":%d,\"expiry\":", p->quantity);
            jbAppendJsonStr(&jb, p->expiry);
            jbPrintf(&jb, ",\"days\":%ld}", days);
            first = 0;
        }
    }
    jbAppend(&jb, "]}");
    sendJson(s, 200, "OK", jb.data);
    jbFree(&jb);
}

static void handleDailySalesGet(SOCKET s, const char *query)
{
    char date[32];
    getQueryParam(query, "date", date, sizeof date);
    if (date[0] == '\0')
        getCurrentDate(date);

    static DaySummary summary;
    char err[128];
    if (!reportGetDailySales(date, &summary, err, sizeof err)) {
        sendJsonError(s, 400, "Bad Request", err);
        return;
    }

    JsonBuf jb;
    jbInit(&jb);
    jbAppend(&jb, "{\"date\":");
    jbAppendJsonStr(&jb, date);
    jbPrintf(&jb,
             ",\"receipts\":%d,\"items\":%d,\"subtotal\":%.2f,"
             "\"discount\":%.2f,\"vat\":%.2f,\"total\":%.2f,\"bestSellers\":[",
             summary.receipts, summary.items, summary.subtotal,
             summary.discount, summary.vat, summary.total);
    int limit = summary.nagg < 10 ? summary.nagg : 10;
    for (int i = 0; i < limit; i++) {
        if (i > 0) jbAppend(&jb, ",");
        jbPrintf(&jb, "{\"id\":%d,\"name\":", summary.agg[i].id);
        jbAppendJsonStr(&jb, summary.agg[i].name);
        jbPrintf(&jb, ",\"qty\":%d,\"revenue\":%.2f}",
                 summary.agg[i].qty, summary.agg[i].revenue);
    }
    jbAppend(&jb, "]}");
    sendJson(s, 200, "OK", jb.data);
    jbFree(&jb);
}

static void handleDailySalesSave(SOCKET s, const char *body)
{
    char date[32], savedPath[64], err[160];
    jsonGetString(body, "date", date, sizeof date);
    if (!reportSaveDailySales(date, savedPath, sizeof savedPath, err, sizeof err)) {
        sendJsonError(s, 400, "Bad Request", err);
        return;
    }
    JsonBuf jb;
    jbInit(&jb);
    jbAppend(&jb, "{\"ok\":true,\"path\":");
    jbAppendJsonStr(&jb, savedPath);
    jbAppend(&jb, "}");
    sendJson(s, 200, "OK", jb.data);
    jbFree(&jb);
}

static void handleUsersGet(SOCKET s)
{
    UserInfo users[AUTH_MAX_USERS];
    int n = authListUsers(users, AUTH_MAX_USERS);
    JsonBuf jb;
    jbInit(&jb);
    jbAppend(&jb, "{\"users\":[");
    for (int i = 0; i < n; i++) {
        if (i > 0) jbAppend(&jb, ",");
        jbAppend(&jb, "{\"username\":");
        jbAppendJsonStr(&jb, users[i].username);
        jbAppend(&jb, ",\"role\":");
        jbAppendJsonStr(&jb, roleToStr(users[i].role));
        jbAppend(&jb, "}");
    }
    jbAppend(&jb, "]}");
    sendJson(s, 200, "OK", jb.data);
    jbFree(&jb);
}

static void handleUserCreate(SOCKET s, const char *body)
{
    char username[64], password[64], err[160];
    int roleInt = 0;
    if (!jsonGetString(body, "username", username, sizeof username) ||
        !jsonGetString(body, "password", password, sizeof password) ||
        !jsonGetInt(body, "role", &roleInt)) {
        sendJsonError(s, 400, "Bad Request", "Username, role, and password are required.");
        return;
    }

    Role r = (roleInt == 1) ? ROLE_ADMIN : (roleInt == 2 ? ROLE_CASHIER : ROLE_NONE);
    if (!authAddUser(username, password, r, err, sizeof err)) {
        sendJsonError(s, 400, "Bad Request", err);
        return;
    }
    sendJson(s, 201, "Created", "{\"ok\":true}");
}

/* ---------------- request router & worker thread ---------------- */

static void dispatchRequest(SOCKET client, ServerCtx *ctx)
{
    char *buf = malloc(MAX_REQ_BYTES + 1);
    if (!buf) {
        closesocket(client);
        return;
    }

    size_t total = 0;
    int headerEnd = -1;
    int contentLen = 0;

    DWORD recvTimeout = 5000;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, (const char *)&recvTimeout, sizeof recvTimeout);

    while (total < MAX_REQ_BYTES) {
        int n = recv(client, buf + total, (int)(MAX_REQ_BYTES - total), 0);
        if (n <= 0) break;
        total += (size_t)n;
        buf[total] = '\0';

        if (headerEnd < 0) {
            char *sep = strstr(buf, "\r\n\r\n");
            if (sep) {
                headerEnd = (int)(sep - buf) + 4;
                contentLen = parseContentLength(buf, sep);
                if (headerEnd + contentLen > MAX_REQ_BYTES)
                    break;
            }
        }
        if (headerEnd >= 0 && (int)total >= headerEnd + contentLen)
            break;
    }

    if (headerEnd < 0) {
        free(buf);
        closesocket(client);
        return;
    }

    char method[16] = "", rawTarget[512] = "";
    if (sscanf(buf, "%15s %511s", method, rawTarget) != 2) {
        sendJsonError(client, 400, "Bad Request", "Malformed HTTP request.");
        free(buf);
        closesocket(client);
        return;
    }

    char path[512], query[512] = "";
    char *qMark = strchr(rawTarget, '?');
    if (qMark) {
        size_t pLen = (size_t)(qMark - rawTarget);
        if (pLen >= sizeof path) pLen = sizeof path - 1;
        memcpy(path, rawTarget, pLen);
        path[pLen] = '\0';
        snprintf(query, sizeof query, "%s", qMark + 1);
    } else {
        snprintf(path, sizeof path, "%s", rawTarget);
    }

    const char *body = buf + headerEnd;

    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/events") == 0) {
        free(buf);
        handleSseEvents(client, ctx);
        closesocket(client);
        return;
    }

    if (strcmp(method, "GET") == 0 && strncmp(path, "/api/", 5) != 0) {
        serveStaticFile(client, path);
        free(buf);
        closesocket(client);
        return;
    }

    EnterCriticalSection(&ctx->lock);

    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/ping") == 0) {
        sendJson(client, 200, "OK", "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/shutdown") == 0) {
        sendJson(client, 200, "OK", "{\"ok\":true}");
        InterlockedExchange(&ctx->shouldStop, 1);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/session") == 0) {
        handleSessionGet(client, &ctx->sess);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/login") == 0) {
        handleLogin(client, body, &ctx->sess);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/logout") == 0) {
        memset(&ctx->sess, 0, sizeof ctx->sess);
        saveProducts(*ctx->head, ctx->productsFile);
        sendJson(client, 200, "OK", "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/change-password") == 0) {
        if (requireLogin(client, &ctx->sess)) {
            char oldP[64], newP[64], err[160];
            if (!jsonGetString(body, "currentPassword", oldP, sizeof oldP) ||
                !jsonGetString(body, "newPassword", newP, sizeof newP)) {
                sendJsonError(client, 400, "Bad Request", "Current and new passwords are required.");
            } else if (!authChangePassword(ctx->sess.username, oldP, newP, err, sizeof err)) {
                sendJsonError(client, 400, "Bad Request", err);
            } else {
                sendJson(client, 200, "OK", "{\"ok\":true}");
            }
        }
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/dashboard") == 0) {
        if (requireLogin(client, &ctx->sess))
            handleDashboard(client, *ctx->head);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/products") == 0) {
        if (requireLogin(client, &ctx->sess))
            handleProductsGet(client, ctx->head, query);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/products") == 0) {
        if (requireAdmin(client, &ctx->sess))
            handleProductCreate(client, ctx->head, ctx->productsFile, body);
    } else if (strncmp(path, "/api/products/", 14) == 0) {
        int id = atoi(path + 14);
        if (strcmp(method, "PUT") == 0) {
            if (requireAdmin(client, &ctx->sess))
                handleProductUpdate(client, *ctx->head, ctx->productsFile, id, body);
        } else if (strcmp(method, "DELETE") == 0) {
            if (requireAdmin(client, &ctx->sess))
                handleProductDelete(client, ctx->head, ctx->productsFile, id);
        } else {
            sendJsonError(client, 405, "Method Not Allowed", "Unsupported method.");
        }
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/billing/preview") == 0) {
        if (requireLogin(client, &ctx->sess))
            handleBilling(client, *ctx->head, ctx->productsFile, ctx->sess.username, body, 0);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/billing/checkout") == 0) {
        if (requireLogin(client, &ctx->sess))
            handleBilling(client, *ctx->head, ctx->productsFile, ctx->sess.username, body, 1);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/reports/low-stock") == 0) {
        if (requireAdmin(client, &ctx->sess))
            handleLowStockReport(client, *ctx->head, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/reports/expiry") == 0) {
        if (requireAdmin(client, &ctx->sess))
            handleExpiryReport(client, *ctx->head, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/reports/daily-sales") == 0) {
        if (requireAdmin(client, &ctx->sess))
            handleDailySalesGet(client, query);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/reports/daily-sales/save") == 0) {
        if (requireAdmin(client, &ctx->sess))
            handleDailySalesSave(client, body);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/users") == 0) {
        if (requireAdmin(client, &ctx->sess))
            handleUsersGet(client);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/users") == 0) {
        if (requireAdmin(client, &ctx->sess))
            handleUserCreate(client, body);
    } else if (strcmp(method, "DELETE") == 0 && strncmp(path, "/api/users/", 11) == 0) {
        if (requireAdmin(client, &ctx->sess)) {
            char targetUser[64], err[160];
            urlDecode(path + 11, targetUser, sizeof targetUser);
            if (!authRemoveUser(targetUser, err, sizeof err))
                sendJsonError(client, 400, "Bad Request", err);
            else
                sendJson(client, 200, "OK", "{\"ok\":true}");
        }
    } else {
        sendJsonError(client, 404, "Not Found", "Unknown endpoint.");
    }

    LeaveCriticalSection(&ctx->lock);

    free(buf);
    closesocket(client);
}

static DWORD WINAPI clientWorker(LPVOID param)
{
    WorkerArgs *wa = (WorkerArgs *)param;
    SOCKET client = wa->client;
    ServerCtx *ctx = wa->ctx;
    free(wa);

    dispatchRequest(client, ctx);
    InterlockedDecrement(&ctx->activeWorkers);
    return 0;
}

/* ---------------- app-window launcher ---------------- */

static int fileExists(const char *path)
{
    DWORD attr = GetFileAttributesA(path);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

static void touchEmptyFile(const char *path)
{
    if (fileExists(path)) return;
    FILE *fp = fopen(path, "wb");
    if (fp) fclose(fp);
}

static void prepareProfileDir(const char *dir)
{
    CreateDirectoryA(dir, NULL);
    char marker[360];
    snprintf(marker, sizeof marker, "%s\\First Run", dir);
    touchEmptyFile(marker);
    snprintf(marker, sizeof marker, "%s\\FirstLaunchAfterInstallation", dir);
    touchEmptyFile(marker);
}

static int findBrowserPath(char *out, size_t outSize, int *isEdgeOut)
{
    const char *chromeCandidates[] = {
        "C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe",
        "C:\\Program Files (x86)\\Google\\Chrome\\Application\\chrome.exe"
    };
    for (size_t i = 0; i < sizeof chromeCandidates / sizeof chromeCandidates[0]; i++) {
        if (fileExists(chromeCandidates[i])) {
            snprintf(out, outSize, "%s", chromeCandidates[i]);
            *isEdgeOut = 0;
            return 1;
        }
    }

    const char *edgeCandidates[] = {
        "C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe",
        "C:\\Program Files\\Microsoft\\Edge\\Application\\msedge.exe"
    };
    for (size_t i = 0; i < sizeof edgeCandidates / sizeof edgeCandidates[0]; i++) {
        if (fileExists(edgeCandidates[i])) {
            snprintf(out, outSize, "%s", edgeCandidates[i]);
            *isEdgeOut = 1;
            return 1;
        }
    }
    return 0;
}

static void launchAppWindow(int port)
{
    char url[128];
    snprintf(url, sizeof url, "http://127.0.0.1:%d/", port);

    char browserPath[MAX_PATH];
    int isEdge = 0;
    if (findBrowserPath(browserPath, sizeof browserPath, &isEdge)) {
        char tempDir[MAX_PATH] = "";
        GetTempPathA(sizeof tempDir, tempDir);

        char profileDir[320];
        snprintf(profileDir, sizeof profileDir, "%sSupermarketInventoryAppProfile", tempDir);
        prepareProfileDir(profileDir);

        char cmd[1280];
        if (isEdge) {
            snprintf(cmd, sizeof cmd,
                     "\"%s\" --app=%s --window-size=1320,840 "
                     "--no-first-run --no-default-browser-check --disable-background-mode "
                     "--disable-features=msEdgeFirstRun,msEdgeFRE "
                     "--user-data-dir=\"%s\"",
                     browserPath, url, profileDir);
        } else {
            snprintf(cmd, sizeof cmd,
                     "\"%s\" --app=%s --window-size=1320,840 "
                     "--no-first-run --no-default-browser-check --disable-background-mode "
                     "--user-data-dir=\"%s\"",
                     browserPath, url, profileDir);
        }

        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        memset(&si, 0, sizeof si);
        memset(&pi, 0, sizeof pi);
        si.cb = sizeof si;

        if (CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return;
        }
    }

    ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
}

/* ---------------- server entry point ---------------- */

static SOCKET bindLoopback(int port, int *actualPort)
{
    SOCKET srv = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (srv == INVALID_SOCKET)
        return INVALID_SOCKET;

    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof opt);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((unsigned short)port);

    if (bind(srv, (struct sockaddr *)&addr, sizeof addr) == SOCKET_ERROR) {
        closesocket(srv);
        return INVALID_SOCKET;
    }
    if (listen(srv, 32) == SOCKET_ERROR) {
        closesocket(srv);
        return INVALID_SOCKET;
    }

    int addrLen = (int)sizeof addr;
    if (getsockname(srv, (struct sockaddr *)&addr, &addrLen) == 0)
        *actualPort = ntohs(addr.sin_port);
    else
        *actualPort = port;

    return srv;
}

int runWebServer(Product **head, const char *productsFile,
                 int preferredPort, int noBrowser)
{
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        return 1;

    int port = 0;
    SOCKET srv = bindLoopback(preferredPort > 0 ? preferredPort : 8765, &port);
    if (srv == INVALID_SOCKET && preferredPort <= 0)
        srv = bindLoopback(0, &port);
    if (srv == INVALID_SOCKET) {
        WSACleanup();
        return 1;
    }

    ServerCtx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.head = head;
    ctx.productsFile = productsFile;
    InitializeCriticalSection(&ctx.lock);

    if (!noBrowser)
        launchAppWindow(port);

    while (!ctx.shouldStop) {
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(srv, &readSet);

        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 300000; /* 300 ms */

        int ready = select(0, &readSet, NULL, NULL, &tv);
        if (ready > 0 && FD_ISSET(srv, &readSet)) {
            SOCKET client = accept(srv, NULL, NULL);
            if (client != INVALID_SOCKET) {
                WorkerArgs *wa = malloc(sizeof *wa);
                if (wa) {
                    wa->client = client;
                    wa->ctx = &ctx;
                    InterlockedIncrement(&ctx.activeWorkers);
                    HANDLE th = CreateThread(NULL, 0, clientWorker, wa, 0, NULL);
                    if (th) {
                        CloseHandle(th);
                    } else {
                        free(wa);
                        InterlockedDecrement(&ctx.activeWorkers);
                        closesocket(client);
                    }
                } else {
                    closesocket(client);
                }
            }
        }

        if (!noBrowser && ctx.hadSseClient && ctx.sseClients == 0) {
            if ((GetTickCount() - ctx.lastSseDisconnectTick) > SSE_CLOSE_GRACE_MS)
                InterlockedExchange(&ctx.shouldStop, 1);
        }
    }

    closesocket(srv);
    for (int i = 0; i < 30 && ctx.activeWorkers > 0; i++)
        Sleep(100);

    DeleteCriticalSection(&ctx.lock);
    WSACleanup();
    return 0;
}
