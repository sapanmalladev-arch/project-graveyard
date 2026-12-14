/*
 * billing.c - checkout: cart, discount, VAT, receipt, stock deduction, sales log
 *
 * Every completed sale is appended to data/sales.txt as plain text:
 *   S|date|receipt|cashier|productId|qty|unitPrice|name      (one line per item)
 *   R|date|receipt|cashier|subtotal|discount|vat|total       (one line per sale)
 * report.c reads this file to build the daily sales report.
 *
 * Change the #defines below to change the store rules.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "billing.h"
#include "utils.h"

#define STORE_NAME    "SUPERMARKET"
#define SALES_FILE    "data/sales.txt"
#define MAX_CART      100
#define VAT_RATE      0.13      /* 13% VAT, applied after the discount */
#define DISCOUNT_MIN  5000.0    /* discount applies when the subtotal reaches this */
#define DISCOUNT_RATE 0.05      /* 5% discount */
#define CUR           "Rs."
#define LINE          "--------------------------------------------------"

typedef struct {
    Product *product;
    int      qty;
} CartItem;

typedef struct {
    double subtotal, discount, vat, total;
} Totals;

/* ---------------- helpers ---------------- */

/* round to 2 decimals (all amounts here are positive) */
static double money(double x)
{
    return (double)(long long)(x * 100.0 + 0.5) / 100.0;
}

static double lineTotal(const CartItem *c)
{
    return money((double)c->product->price * c->qty);
}

static int findInCart(const CartItem *cart, int n, const Product *p)
{
    for (int i = 0; i < n; i++)
        if (cart[i].product == p)
            return i;
    return -1;
}

static Totals calcTotals(const CartItem *cart, int n)
{
    Totals t;
    double sub = 0.0;
    for (int i = 0; i < n; i++)
        sub += lineTotal(&cart[i]);

    t.subtotal = money(sub);
    t.discount = (t.subtotal >= DISCOUNT_MIN) ? money(t.subtotal * DISCOUNT_RATE) : 0.0;
    t.vat      = money((t.subtotal - t.discount) * VAT_RATE);
    t.total    = money(t.subtotal - t.discount + t.vat);
    return t;
}

/* item table + totals, shared by the cart preview and the final receipt */
static void printBody(const CartItem *cart, int n, const Totals *t)
{
    printf("%-22s %4s %9s %11s\n", "Item", "Qty", "Price", "Total");
    printf("%s\n", LINE);
    for (int i = 0; i < n; i++)
        printf("%-22.22s %4d %9.2f %11.2f\n",
               cart[i].product->name, cart[i].qty,
               cart[i].product->price, lineTotal(&cart[i]));
    printf("%s\n", LINE);
    printf("%-37s %11.2f\n", "Subtotal:", t->subtotal);
    if (t->discount > 0.0)
        printf("%-37s %11.2f\n", "Discount (5%):", -t->discount);
    printf("%-37s %11.2f\n", "VAT (13%):", t->vat);
    printf("%s\n", LINE);
    printf("%-37s %11.2f\n", "TOTAL (" CUR "):", t->total);
}

static int nextReceiptNo(void)
{
    FILE *fp = fopen(SALES_FILE, "r");
    if (!fp)
        return 1;

    int max = 0;
    char line[256];
    while (fgets(line, sizeof line, fp)) {
        int no;
        if (line[0] == 'R' && sscanf(line, "R|%*[^|]|%d", &no) == 1 && no > max)
            max = no;
    }
    fclose(fp);
    return max + 1;
}

/* the log uses '|' as a separator, so never let it appear inside a field */
static void sanitize(const char *src, char *dst, size_t size)
{
    snprintf(dst, size, "%s", src);
    for (char *c = dst; *c; c++)
        if (*c == '|' || *c == '\n')
            *c = ' ';
}

static void logSale(const char *date, int receiptNo, const char *cashier,
                    const CartItem *cart, int n, const Totals *t)
{
    FILE *fp = fopen(SALES_FILE, "a");
    if (!fp) {
        printf("Warning: this sale could not be written to the sales log.\n");
        return;
    }

    char who[30], item[50];
    sanitize(cashier, who, sizeof who);

    for (int i = 0; i < n; i++) {
        sanitize(cart[i].product->name, item, sizeof item);
        fprintf(fp, "S|%s|%d|%s|%d|%d|%.2f|%s\n", date, receiptNo, who,
                cart[i].product->id, cart[i].qty, cart[i].product->price, item);
    }
    fprintf(fp, "R|%s|%d|%s|%.2f|%.2f|%.2f|%.2f\n", date, receiptNo, who,
            t->subtotal, t->discount, t->vat, t->total);
    fclose(fp);
}

static void printReceipt(const CartItem *cart, int n, const Totals *t, int receiptNo,
                         const char *date, const char *cashier, double paid, double change)
{
    printf("\n==================================================\n");
    printf("                  %s\n", STORE_NAME);
    printf("==================================================\n");
    printf("Receipt No : %04d          Date: %s\n", receiptNo, date);
    printf("Cashier    : %s\n", cashier);
    printf("%s\n", LINE);
    printBody(cart, n, t);
    printf("%-37s %11.2f\n", "Paid:", paid);
    printf("%-37s %11.2f\n", "Change:", change);
    printf("==================================================\n");
    printf("            Thank you for shopping!\n");
    printf("==================================================\n");
}

/* ---------------- public function ---------------- */

void startBilling(Product *head, const char *cashier)
{
    printf("=== BILLING ===\n");
    if (!head) {
        printf("No products in stock. Nothing to sell.\n");
        return;
    }

    char today[11];
    getCurrentDate(today);

    CartItem cart[MAX_CART];
    int n = 0;

    /* ---- build the cart ---- */
    while (1) {
        int id = getInt("\nProduct ID (0 = finish, -1 = cancel sale): ", -1, 999999);

        if (id == -1) {
            printf("Sale cancelled. Stock unchanged.\n");
            return;
        }
        if (id == 0) {
            if (n == 0) {
                printf("The cart is empty. Add an item, or enter -1 to cancel.\n");
                continue;
            }
            break;
        }

        Product *p = searchById(head, id);
        if (!p) {
            printf("No product with ID %d.\n", id);
            continue;
        }
        if (strcmp(p->expiry, today) < 0) {      /* YYYY-MM-DD compares correctly as text */
            printf("Cannot sell \"%s\": it expired on %s.\n", p->name, p->expiry);
            continue;
        }

        int idx = findInCart(cart, n, p);
        int available = p->quantity - (idx >= 0 ? cart[idx].qty : 0);
        if (available <= 0) {
            printf("\"%s\" is out of stock (or all of it is already in the cart).\n", p->name);
            continue;
        }
        if (idx < 0 && n >= MAX_CART) {
            printf("The cart is full (%d different items).\n", MAX_CART);
            continue;
        }

        printf("%s  -  %s %.2f each, %d available\n", p->name, CUR, p->price, available);
        char prompt[48];
        snprintf(prompt, sizeof prompt, "Quantity (1-%d): ", available);
        int q = getInt(prompt, 1, available);

        if (idx >= 0) {
            cart[idx].qty += q;
        } else {
            cart[n].product = p;
            cart[n].qty = q;
            n++;
        }
        printf("Added. The cart has %d item line(s).\n", n);
    }

    /* ---- show the bill and confirm ---- */
    Totals t = calcTotals(cart, n);
    printf("\n--- CART ---\n");
    printBody(cart, n, &t);

    if (getInt("\nConfirm sale? (1 = yes, 0 = cancel): ", 0, 1) == 0) {
        printf("Sale cancelled. Stock unchanged.\n");
        return;
    }

    double paid   = getFloat("Amount paid by customer: ", (float)(t.total - 0.005), 10000000.0f);
    double change = money(paid - t.total);
    int receiptNo = nextReceiptNo();

    /* ---- complete the sale ---- */
    for (int i = 0; i < n; i++)
        cart[i].product->quantity -= cart[i].qty;

    logSale(today, receiptNo, cashier, cart, n, &t);
    printReceipt(cart, n, &t, receiptNo, today, cashier, paid, change);
}

/* ---------------- non-interactive API helpers ---------------- */

static int buildCartFromInputs(Product *head, const BillingLineInput *inputs, int inputCount,
                               const char *today, CartItem *cart, int *outCount,
                               char *errOut, size_t errSize)
{
    if (!inputs || inputCount <= 0) {
        snprintf(errOut, errSize, "Cart is empty. Add at least one item.");
        return 0;
    }

    int n = 0;
    for (int i = 0; i < inputCount; i++) {
        int id = inputs[i].id;
        int qty = inputs[i].qty;
        if (qty <= 0) {
            snprintf(errOut, errSize, "Quantity for product ID %d must be at least 1.", id);
            return 0;
        }
        Product *p = searchById(head, id);
        if (!p) {
            snprintf(errOut, errSize, "No product with ID %d.", id);
            return 0;
        }
        if (strcmp(p->expiry, today) < 0) {
            snprintf(errOut, errSize, "Cannot sell \"%s\": it expired on %s.", p->name, p->expiry);
            return 0;
        }

        int idx = findInCart(cart, n, p);
        int currentInCart = idx >= 0 ? cart[idx].qty : 0;
        if (currentInCart + qty > p->quantity) {
            snprintf(errOut, errSize, "Insufficient stock for \"%s\" (%d available).",
                     p->name, p->quantity);
            return 0;
        }

        if (idx >= 0) {
            cart[idx].qty += qty;
        } else {
            if (n >= MAX_CART) {
                snprintf(errOut, errSize, "The cart is full (%d different items).", MAX_CART);
                return 0;
            }
            cart[n].product = p;
            cart[n].qty = qty;
            n++;
        }
    }

    *outCount = n;
    return 1;
}

static void fillBillingResult(BillingResult *out, const CartItem *cart, int n,
                              const Totals *t, int receiptNo, const char *date,
                              const char *cashier, double paid, double change)
{
    memset(out, 0, sizeof *out);
    out->subtotal = t->subtotal;
    out->discount = t->discount;
    out->vat = t->vat;
    out->total = t->total;
    out->paid = paid;
    out->change = change;
    out->receiptNo = receiptNo;
    snprintf(out->date, sizeof out->date, "%s", date ? date : "");
    snprintf(out->cashier, sizeof out->cashier, "%s", cashier ? cashier : "");
    out->lineCount = n;
    for (int i = 0; i < n; i++) {
        out->lines[i].id = cart[i].product->id;
        snprintf(out->lines[i].name, sizeof out->lines[i].name, "%s", cart[i].product->name);
        out->lines[i].unitPrice = cart[i].product->price;
        out->lines[i].qty = cart[i].qty;
        out->lines[i].lineTotal = lineTotal(&cart[i]);
    }
}

int billingPreview(Product *head, const BillingLineInput *inputs, int inputCount,
                   BillingResult *out, char *errOut, size_t errSize)
{
    char today[11];
    getCurrentDate(today);

    CartItem cart[MAX_CART];
    int n = 0;
    if (!buildCartFromInputs(head, inputs, inputCount, today, cart, &n, errOut, errSize))
        return 0;

    Totals t = calcTotals(cart, n);
    fillBillingResult(out, cart, n, &t, 0, today, "", 0.0, 0.0);
    return 1;
}

int billingCheckout(Product *head, const char *cashier, const BillingLineInput *inputs,
                    int inputCount, double paid, BillingResult *out,
                    char *errOut, size_t errSize)
{
    char today[11];
    getCurrentDate(today);

    CartItem cart[MAX_CART];
    int n = 0;
    if (!buildCartFromInputs(head, inputs, inputCount, today, cart, &n, errOut, errSize))
        return 0;

    Totals t = calcTotals(cart, n);
    if (paid < t.total - 0.005) {
        snprintf(errOut, errSize, "Amount paid (Rs. %.2f) is less than total (Rs. %.2f).",
                 paid, t.total);
        return 0;
    }

    double change = money(paid - t.total);
    if (change < 0.0) change = 0.0;
    int receiptNo = nextReceiptNo();

    for (int i = 0; i < n; i++)
        cart[i].product->quantity -= cart[i].qty;

    logSale(today, receiptNo, cashier, cart, n, &t);
    fillBillingResult(out, cart, n, &t, receiptNo, today, cashier, money(paid), change);
    return 1;
}
