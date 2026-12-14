/*
 * product.c - linked-list operations on products
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "product.h"
#include "utils.h"

/* ---------------- helpers ---------------- */

static int compareIgnoreCase(const char *a, const char *b)
{
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb)
            return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

/* 1 if needle appears anywhere inside hay, ignoring case */
static int containsIgnoreCase(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    if (n == 0)
        return 1;
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < n && hay[i] &&
               tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i]))
            i++;
        if (i == n)
            return 1;
    }
    return 0;
}

/* Accepts only real dates written as YYYY-MM-DD */
static int validDate(const char *s)
{
    if (strlen(s) != 10)
        return 0;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) {
            if (s[i] != '-') return 0;
        } else if (!isdigit((unsigned char)s[i])) {
            return 0;
        }
    }

    int y, m, d;
    if (sscanf(s, "%d-%d-%d", &y, &m, &d) != 3)
        return 0;
    if (y < 2000 || y > 2100 || m < 1 || m > 12 || d < 1)
        return 0;

    static const int daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int maxDay = daysInMonth[m - 1];
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0))
        maxDay = 29;
    return d <= maxDay;
}

/* Keeps asking until a valid date is typed, then copies it into out[11] */
static void readExpiry(char *out)
{
    char tmp[32];
    while (1) {
        getString("Expiry date (YYYY-MM-DD): ", tmp, (int)sizeof tmp);
        if (validDate(tmp)) {
            strcpy(out, tmp);
            return;
        }
        printf("Invalid date. Use the format YYYY-MM-DD, e.g. 2027-03-15.\n");
    }
}

static int compareProducts(const Product *a, const Product *b, SortKey key)
{
    switch (key) {
        case SORT_BY_ID:
            return (a->id > b->id) - (a->id < b->id);
        case SORT_BY_PRICE:
            return (a->price > b->price) - (a->price < b->price);
        case SORT_BY_QUANTITY:
            return a->quantity - b->quantity;
        case SORT_BY_NAME:
        default:
            return compareIgnoreCase(a->name, b->name);
    }
}

/* ---------------- public functions ---------------- */

void addProduct(Product **head)
{
    printf("=== ADD PRODUCT ===\n");

    int id;
    while (1) {
        id = getInt("Product ID: ", 1, 999999);
        if (searchById(*head, id))
            printf("ID %d already exists. Choose a different ID.\n", id);
        else
            break;
    }

    Product *p = malloc(sizeof *p);
    if (!p) {
        printf("Out of memory. Product not added.\n");
        return;
    }

    p->id = id;
    getString("Name: ", p->name, (int)sizeof p->name);
    getString("Category: ", p->category, (int)sizeof p->category);
    p->price    = getFloat("Price: ", 0.01f, 1000000.0f);
    p->quantity = getInt("Quantity: ", 0, 100000);
    readExpiry(p->expiry);
    p->next = NULL;

    /* append at the tail so products stay in the order they were added */
    if (!*head) {
        *head = p;
    } else {
        Product *t = *head;
        while (t->next)
            t = t->next;
        t->next = p;
    }
    printf("Product \"%s\" added.\n", p->name);
}

void viewProducts(const Product *head)
{
    if (!head) {
        printf("No products in stock.\n");
        return;
    }

    printf("\n%-6s %-24s %-14s %10s %6s  %-10s\n",
           "ID", "Name", "Category", "Price", "Qty", "Expiry");
    printf("-------------------------------------------------------------------------\n");

    int count = 0;
    for (const Product *p = head; p; p = p->next) {
        printf("%-6d %-24.24s %-14.14s %10.2f %6d  %-10s\n",
               p->id, p->name, p->category, p->price, p->quantity, p->expiry);
        count++;
    }
    printf("-------------------------------------------------------------------------\n");
    printf("%d product(s)\n", count);
}

void printProduct(const Product *p)
{
    printf("\n  ID       : %d\n", p->id);
    printf("  Name     : %s\n", p->name);
    printf("  Category : %s\n", p->category);
    printf("  Price    : %.2f\n", p->price);
    printf("  Quantity : %d\n", p->quantity);
    printf("  Expiry   : %s\n", p->expiry);
}

Product *searchById(Product *head, int id)
{
    for (Product *p = head; p; p = p->next)
        if (p->id == id)
            return p;
    return NULL;
}

/* Case-insensitive; matches if the name CONTAINS the text ("mil" finds "Milk") */
Product *searchByName(Product *head, const char *name)
{
    for (Product *p = head; p; p = p->next)
        if (containsIgnoreCase(p->name, name))
            return p;
    return NULL;
}

void updateProduct(Product *head)
{
    printf("=== UPDATE PRODUCT ===\n");
    if (!head) {
        printf("No products to update.\n");
        return;
    }

    int id = getInt("Enter ID of product to update: ", 1, 999999);
    Product *p = searchById(head, id);
    if (!p) {
        printf("No product with ID %d.\n", id);
        return;
    }

    int choice;
    do {
        printProduct(p);
        printf("\nWhat do you want to change?\n");
        printf("1. Name\n2. Category\n3. Price\n4. Quantity\n5. Expiry date\n0. Done\n");

        choice = getInt("Choice: ", 0, 5);
        switch (choice) {
            case 1: getString("New name: ", p->name, (int)sizeof p->name);             break;
            case 2: getString("New category: ", p->category, (int)sizeof p->category); break;
            case 3: p->price    = getFloat("New price: ", 0.01f, 1000000.0f);          break;
            case 4: p->quantity = getInt("New quantity: ", 0, 100000);                 break;
            case 5: readExpiry(p->expiry);                                             break;
            case 0: printf("Update finished.\n");                                      break;
        }
    } while (choice != 0);
}

void deleteProduct(Product **head)
{
    printf("=== DELETE PRODUCT ===\n");
    if (!*head) {
        printf("No products to delete.\n");
        return;
    }

    int id = getInt("Enter ID of product to delete: ", 1, 999999);

    Product *prev = NULL;
    Product *cur  = *head;
    while (cur && cur->id != id) {
        prev = cur;
        cur  = cur->next;
    }
    if (!cur) {
        printf("No product with ID %d.\n", id);
        return;
    }

    printProduct(cur);
    if (getInt("\nDelete this product? (1 = yes, 0 = no): ", 0, 1) == 0) {
        printf("Cancelled.\n");
        return;
    }

    if (prev) prev->next = cur->next;
    else      *head = cur->next;
    free(cur);
    printf("Product deleted.\n");
}

/* Insertion sort by relinking nodes. Stable: equal items keep their order. */
void sortProducts(Product **head, SortKey key)
{
    Product *sorted = NULL;
    Product *cur = *head;

    while (cur) {
        Product *next = cur->next;

        if (!sorted || compareProducts(cur, sorted, key) < 0) {
            cur->next = sorted;
            sorted = cur;
        } else {
            Product *s = sorted;
            while (s->next && compareProducts(s->next, cur, key) <= 0)
                s = s->next;
            cur->next = s->next;
            s->next = cur;
        }
        cur = next;
    }
    *head = sorted;
}

void freeProducts(Product **head)
{
    Product *cur = *head;
    while (cur) {
        Product *next = cur->next;
        free(cur);
        cur = next;
    }
    *head = NULL;
}

/* ---------------- non-interactive API helpers ---------------- */

int productValidDate(const char *s)
{
    return s && validDate(s);
}

int productMatchesQuery(const Product *p, const char *query)
{
    if (!p) return 0;
    if (!query || query[0] == '\0') return 1;

    char idBuf[24];
    snprintf(idBuf, sizeof idBuf, "%d", p->id);
    if (strstr(idBuf, query) != NULL)
        return 1;

    return containsIgnoreCase(p->name, query) || containsIgnoreCase(p->category, query);
}

static int validateProductFields(int id, const char *name, const char *category,
                                 float price, int quantity, const char *expiry,
                                 char *errOut, size_t errSize)
{
    if (id < 1 || id > 999999) {
        snprintf(errOut, errSize, "Product ID must be between 1 and 999999.");
        return 0;
    }
    if (!name || name[0] == '\0') {
        snprintf(errOut, errSize, "Product name cannot be empty.");
        return 0;
    }
    if (!category || category[0] == '\0') {
        snprintf(errOut, errSize, "Category cannot be empty.");
        return 0;
    }
    if (price < 0.01f || price > 1000000.0f) {
        snprintf(errOut, errSize, "Price must be between 0.01 and 1000000.00.");
        return 0;
    }
    if (quantity < 0 || quantity > 100000) {
        snprintf(errOut, errSize, "Quantity must be between 0 and 100000.");
        return 0;
    }
    if (!expiry || !validDate(expiry)) {
        snprintf(errOut, errSize, "Invalid expiry date. Use YYYY-MM-DD (year 2000-2100).");
        return 0;
    }
    return 1;
}

int productAddData(Product **head, int id, const char *name, const char *category,
                   float price, int quantity, const char *expiry,
                   char *errOut, size_t errSize)
{
    if (!validateProductFields(id, name, category, price, quantity, expiry, errOut, errSize))
        return 0;

    if (searchById(*head, id)) {
        snprintf(errOut, errSize, "ID %d already exists. Choose a different ID.", id);
        return 0;
    }

    Product *p = malloc(sizeof *p);
    if (!p) {
        snprintf(errOut, errSize, "Out of memory. Product not added.");
        return 0;
    }

    p->id = id;
    snprintf(p->name, sizeof p->name, "%s", name);
    snprintf(p->category, sizeof p->category, "%s", category);
    p->price = price;
    p->quantity = quantity;
    snprintf(p->expiry, sizeof p->expiry, "%s", expiry);
    p->next = NULL;

    if (!*head) {
        *head = p;
    } else {
        Product *t = *head;
        while (t->next)
            t = t->next;
        t->next = p;
    }
    return 1;
}

int productUpdateData(Product *head, int id, const char *name, const char *category,
                      float price, int quantity, const char *expiry,
                      char *errOut, size_t errSize)
{
    Product *p = searchById(head, id);
    if (!p) {
        snprintf(errOut, errSize, "No product with ID %d.", id);
        return 0;
    }
    if (!validateProductFields(id, name, category, price, quantity, expiry, errOut, errSize))
        return 0;

    snprintf(p->name, sizeof p->name, "%s", name);
    snprintf(p->category, sizeof p->category, "%s", category);
    p->price = price;
    p->quantity = quantity;
    snprintf(p->expiry, sizeof p->expiry, "%s", expiry);
    return 1;
}

int productDeleteById(Product **head, int id, char *errOut, size_t errSize)
{
    Product *prev = NULL;
    Product *cur = *head;
    while (cur && cur->id != id) {
        prev = cur;
        cur = cur->next;
    }
    if (!cur) {
        snprintf(errOut, errSize, "No product with ID %d.", id);
        return 0;
    }
    if (prev) prev->next = cur->next;
    else *head = cur->next;
    free(cur);
    return 1;
}
