#ifndef REPORT_H
#define REPORT_H

#include "product.h"

void lowStockReport(const Product *head, int threshold);
void expiryReport(const Product *head, int daysAhead);
void dailySalesReport(void);

#endif
