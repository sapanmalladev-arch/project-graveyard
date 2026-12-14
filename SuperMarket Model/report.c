/*
 * report.c - low-stock report, expiry report, daily sales report
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "report.h"
#include "utils.h"

#define SALES_FILE "data/sales.txt"      /* written by billing.c */
#define MAX_ITEMS  REPORT_MAX_ITEMS
#define TOP_N      5
#define LINE       "--------------------------------------------------------------"

/* ================================================================
 * Low-stock report
 * ================================================================ */
void lowStockReport(const Product *head, int threshold)
{
    printf("=== LOW-STOCK REPORT (quantity <= %d) ===\n", threshold);

    int count = 0;
    for (const Product *p = head; p; p = p->next) {
        if (p->quantity > threshold)
            continue;
        if (count == 0) {
            printf("\n%-6s %-24s %-14s %6s  %s\n", "ID", "Name", "Category", "Qty", "Status");
            printf("%s\n", LINE);
        }
        printf("%-6d %-24.24s %-14.14s %6d  %s\n", p->id, p->name, p->category,
               p->quantity, p->quantity == 0 ? "OUT OF STOCK" : "LOW");
        count++;
    }

    if (count == 0)
        printf("\nNo products at or below %d units. Stock levels look fine.\n", threshold);
    else
        printf("%s\n%d product(s) need restocking.\n", LINE, count);
}

/* ================================================================
 * Expiry report
 * ================================================================ */

/* days from today until the given YYYY-MM-DD date (negative = already past) */
static int daysUntil(const char *date, long *days)
{
    int y, m, d;
    if (sscanf(date, "%d-%d-%d", &y, &m, &d) != 3)
        return 0;

    struct tm t;
    memset(&t, 0, sizeof t);
    t.tm_year  = y - 1900;
    t.tm_mon   = m - 1;
    t.tm_mday  = d;
    t.tm_hour  = 12;          /* noon avoids daylight-saving edge cases */
    t.tm_isdst = -1;
    time_t expiry = mktime(&t);

    time_t now = time(NULL);
    struct tm today = *localtime(&now);
    today.tm_hour  = 12;
    today.tm_min   = 0;
    today.tm_sec   = 0;
    today.tm_isdst = -1;
    time_t base = mktime(&today);

    if (expiry == (time_t)-1 || base == (time_t)-1)
        return 0;

    double diff = difftime(expiry, base) / 86400.0;
    *days = (long)(diff + (diff >= 0 ? 0.5 : -0.5));      /* round to nearest day */
    return 1;
}

static void expiryHeader(const char *title)
{
    printf("\n%s\n", title);
    printf("%-6s %-24s %6s  %-10s  %s\n", "ID", "Name", "Qty", "Expiry", "Status");
    printf("%s\n", LINE);
}

static void expiryRow(const Product *p, long days)
{
    char status[40];
    if (days < 0)       snprintf(status, sizeof status, "expired %ld day(s) ago", -days);
    else if (days == 0) snprintf(status, sizeof status, "expires TODAY");
    else                snprintf(status, sizeof status, "in %ld day(s)", days);

    printf("%-6d %-24.24s %6d  %-10s  %s\n", p->id, p->name, p->quantity, p->expiry, status);
}

void expiryReport(const Product *head, int daysAhead)
{
    printf("=== EXPIRY REPORT (expired + expiring within %d day(s)) ===\n", daysAhead);

    int expired = 0, soon = 0;
    long days;

    for (const Product *p = head; p; p = p->next) {
        if (daysUntil(p->expiry, &days) && days < 0) {
            if (expired++ == 0) expiryHeader("-- ALREADY EXPIRED --");
            expiryRow(p, days);
        }
    }
    for (const Product *p = head; p; p = p->next) {
        if (daysUntil(p->expiry, &days) && days >= 0 && days <= daysAhead) {
            if (soon++ == 0) expiryHeader("-- EXPIRING SOON --");
            expiryRow(p, days);
        }
    }

    if (expired + soon == 0)
        printf("\nNothing is expired or expiring within %d day(s).\n", daysAhead);
    else
        printf("%s\n%d expired, %d expiring soon.\n", LINE, expired, soon);
}

/* ================================================================
 * Daily sales report
 * ================================================================ */

static int cmpQtyDesc(const void *a, const void *b)
{
    return ((const ItemTotal *)b)->qty - ((const ItemTotal *)a)->qty;
}

/* Reads data/sales.txt and totals everything sold on `date`.
 * Returns 0 if the sales file does not exist yet. */
static int computeDay(const char *date, DaySummary *s)
{
    memset(s, 0, sizeof *s);

    FILE *fp = fopen(SALES_FILE, "r");
    if (!fp)
        return 0;

    char line[256];
    while (fgets(line, sizeof line, fp)) {
        char d[11], cashier[30], name[50];
        int receipt, id, qty;
        double price, sub, disc, vat, total;

        if (sscanf(line, "R|%10[^|]|%d|%29[^|]|%lf|%lf|%lf|%lf",
                   d, &receipt, cashier, &sub, &disc, &vat, &total) == 7) {
            if (strcmp(d, date) == 0) {
                s->receipts++;
                s->subtotal += sub;
                s->discount += disc;
                s->vat      += vat;
                s->total    += total;
            }
        } else if (sscanf(line, "S|%10[^|]|%d|%29[^|]|%d|%d|%lf|%49[^\n]",
                          d, &receipt, cashier, &id, &qty, &price, name) == 7) {
            if (strcmp(d, date) != 0)
                continue;

            s->items += qty;

            int i = 0;
            while (i < s->nagg && s->agg[i].id != id)
                i++;
            if (i == s->nagg) {
                if (s->nagg >= MAX_ITEMS)
                    continue;
                s->agg[i].id = id;
                snprintf(s->agg[i].name, sizeof s->agg[i].name, "%s", name);
                s->nagg++;
            }
            s->agg[i].qty     += qty;
            s->agg[i].revenue += price * qty;
        }
    }
    fclose(fp);
    return 1;
}

static void printSummary(FILE *out, const char *date, DaySummary *s)
{
    fprintf(out, "\nSALES REPORT FOR %s\n", date);
    fprintf(out, "%s\n", LINE);

    if (s->receipts == 0) {
        fprintf(out, "No sales recorded on this date.\n");
        return;
    }

    fprintf(out, "%-22s: %d\n",       "Sales (receipts)", s->receipts);
    fprintf(out, "%-22s: %d\n",       "Items sold",       s->items);
    fprintf(out, "%-22s: Rs. %.2f\n", "Subtotal",         s->subtotal);
    fprintf(out, "%-22s: Rs. %.2f\n", "Discounts given",  s->discount);
    fprintf(out, "%-22s: Rs. %.2f\n", "VAT collected",    s->vat);
    fprintf(out, "%-22s: Rs. %.2f\n", "TOTAL REVENUE",    s->total);

    qsort(s->agg, (size_t)s->nagg, sizeof s->agg[0], cmpQtyDesc);

    fprintf(out, "\nBest sellers (by quantity)\n");
    fprintf(out, "%s\n", LINE);
    for (int i = 0; i < s->nagg && i < TOP_N; i++)
        fprintf(out, "%d. %-24.24s %5d unit(s)   Rs. %.2f\n",
                i + 1, s->agg[i].name, s->agg[i].qty, s->agg[i].revenue);
}

/* accepts only text shaped like YYYY-MM-DD (keeps odd characters out of file names) */
static int looksLikeDate(const char *s)
{
    if (strlen(s) != 10)
        return 0;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) {
            if (s[i] != '-') return 0;
        } else if (s[i] < '0' || s[i] > '9') {
            return 0;
        }
    }
    return 1;
}

void dailySalesReport(void)
{
    static DaySummary summary;           /* large, so keep it off the stack */

    printf("=== DAILY SALES REPORT ===\n");
    printf("1. Today\n");
    printf("2. Another date\n");
    int choice = getInt("Choice: ", 1, 2);

    char date[32];
    if (choice == 1) {
        getCurrentDate(date);
    } else {
        getString("Date (YYYY-MM-DD): ", date, (int)sizeof date);
        if (!looksLikeDate(date)) {
            printf("Invalid date. Use the format YYYY-MM-DD.\n");
            return;
        }
    }

    if (!computeDay(date, &summary)) {
        printf("No sales have been recorded yet.\n");
        return;
    }

    printSummary(stdout, date, &summary);
    if (summary.receipts == 0)
        return;

    if (getInt("\nSave this report to a file? (1 = yes, 0 = no): ", 0, 1) == 1) {
        char path[64];
        snprintf(path, sizeof path, "data/report_%s.txt", date);
        FILE *fp = fopen(path, "w");
        if (!fp) {
            printf("Could not create %s.\n", path);
            return;
        }
        printSummary(fp, date, &summary);
        fclose(fp);
        printf("Report saved to %s\n", path);
    }
}

/* ---------------- non-interactive API helpers ---------------- */

int reportDaysUntil(const char *date, long *days)
{
    return date && days && daysUntil(date, days);
}

int reportGetDailySales(const char *date, DaySummary *out, char *errOut, size_t errSize)
{
    char targetDate[32];
    if (!date || date[0] == '\0') {
        getCurrentDate(targetDate);
    } else {
        if (!looksLikeDate(date)) {
            snprintf(errOut, errSize, "Invalid date. Use YYYY-MM-DD.");
            return 0;
        }
        snprintf(targetDate, sizeof targetDate, "%s", date);
    }

    if (!computeDay(targetDate, out)) {
        memset(out, 0, sizeof *out);
        return 1; /* no sales file yet -> empty summary (0 receipts) */
    }
    qsort(out->agg, (size_t)out->nagg, sizeof out->agg[0], cmpQtyDesc);
    return 1;
}

int reportSaveDailySales(const char *date, char *savedPathOut, size_t pathSize,
                         char *errOut, size_t errSize)
{
    char targetDate[32];
    if (!date || date[0] == '\0') {
        getCurrentDate(targetDate);
    } else {
        if (!looksLikeDate(date)) {
            snprintf(errOut, errSize, "Invalid date. Use YYYY-MM-DD.");
            return 0;
        }
        snprintf(targetDate, sizeof targetDate, "%s", date);
    }

    static DaySummary summary;
    if (!computeDay(targetDate, &summary) || summary.receipts == 0) {
        snprintf(errOut, errSize, "No sales recorded on %s to save.", targetDate);
        return 0;
    }

    char path[64];
    snprintf(path, sizeof path, "data/report_%s.txt", targetDate);
    FILE *fp = fopen(path, "w");
    if (!fp) {
        snprintf(errOut, errSize, "Could not create %s.", path);
        return 0;
    }
    printSummary(fp, targetDate, &summary);
    fclose(fp);
    if (savedPathOut && pathSize > 0)
        snprintf(savedPathOut, pathSize, "%s", path);
    return 1;
}
