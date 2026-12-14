#ifndef PRODUCT_H
#define PRODUCT_H

#include <stddef.h>

typedef struct Product {
    int id;
    char name[50];
    char category[30];
    float price;
    int quantity;
    char expiry[11];          /* "YYYY-MM-DD" */
    struct Product *next;     /* linked list */
} Product;

/* values match the sort menu choices in main.c */
typedef enum { SORT_BY_ID = 0, SORT_BY_NAME = 1, SORT_BY_PRICE = 2, SORT_BY_QUANTITY = 3 } SortKey;

void     addProduct(Product **head);
void     viewProducts(const Product *head);
void     printProduct(const Product *p);
Product *searchById(Product *head, int id);
Product *searchByName(Product *head, const char *name);
void     updateProduct(Product *head);
void     deleteProduct(Product **head);
void     sortProducts(Product **head, SortKey key);
void     freeProducts(Product **head);

/* Non-interactive API helpers for web UI */
int      productValidDate(const char *s);
int      productMatchesQuery(const Product *p, const char *query);
int      productAddData(Product **head, int id, const char *name, const char *category,
                        float price, int quantity, const char *expiry,
                        char *errOut, size_t errSize);
int      productUpdateData(Product *head, int id, const char *name, const char *category,
                           float price, int quantity, const char *expiry,
                           char *errOut, size_t errSize);
int      productDeleteById(Product **head, int id, char *errOut, size_t errSize);

#endif
