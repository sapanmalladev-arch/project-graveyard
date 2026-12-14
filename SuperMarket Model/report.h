#ifndef REPORT_H
#define REPORT_H

#include <stddef.h>
#include "product.h"

#define REPORT_MAX_ITEMS 500

typedef struct {
    int    id;
    char   name[50];
    int    qty;
    double revenue;
} ItemTotal;

typedef struct {
    int       receipts, items;
    double    subtotal, discount, vat, total;
    ItemTotal agg[REPORT_MAX_ITEMS];
    int       nagg;
} DaySummary;

void lowStockReport(const Product *head, int threshold);
void expiryReport(const Product *head, int daysAhead);
void dailySalesReport(void);

/* Non-interactive API helpers for web UI */
int  reportDaysUntil(const char *date, long *days);
int  reportGetDailySales(const char *date, DaySummary *out, char *errOut, size_t errSize);
int  reportSaveDailySales(const char *date, char *savedPathOut, size_t pathSize,
                          char *errOut, size_t errSize);

#endif
