#ifndef BILLING_H
#define BILLING_H

#include "product.h"

/* Runs one checkout: build cart, print receipt, deduct stock, log the sale. */
void startBilling(Product *head, const char *cashier);

#endif
