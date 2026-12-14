#ifndef PRODUCT_H
#define PRODUCT_H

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
typedef enum { SORT_BY_NAME = 1, SORT_BY_PRICE = 2, SORT_BY_QUANTITY = 3 } SortKey;

void     addProduct(Product **head);
void     viewProducts(const Product *head);
void     printProduct(const Product *p);
Product *searchById(Product *head, int id);
Product *searchByName(Product *head, const char *name);
void     updateProduct(Product *head);
void     deleteProduct(Product **head);
void     sortProducts(Product **head, SortKey key);
void     freeProducts(Product **head);

#endif
