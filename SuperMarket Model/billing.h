#ifndef BILLING_H
#define BILLING_H

#include <stddef.h>
#include "product.h"

#define BILLING_MAX_CART 100

typedef struct {
    int id;
    int qty;
} BillingLineInput;

typedef struct {
    int id;
    char name[50];
    float unitPrice;
    int qty;
    double lineTotal;
} BillingLineResult;

typedef struct {
    double subtotal;
    double discount;
    double vat;
    double total;
    double paid;
    double change;
    int receiptNo;
    char date[11];
    char cashier[30];
    BillingLineResult lines[BILLING_MAX_CART];
    int lineCount;
} BillingResult;

/* Runs one checkout: build cart, print receipt, deduct stock, log the sale. */
void startBilling(Product *head, const char *cashier);

/* Non-interactive API helpers for web UI */
int billingPreview(Product *head, const BillingLineInput *inputs, int inputCount,
                   BillingResult *out, char *errOut, size_t errSize);
int billingCheckout(Product *head, const char *cashier, const BillingLineInput *inputs,
                    int inputCount, double paid, BillingResult *out,
                    char *errOut, size_t errSize);

#endif
