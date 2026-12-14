/*
 * file_io.c - save and load the product list (binary file)
 *
 * The file is a plain sequence of ProductRecord structs. The linked-list
 * "next" pointer is never written, because a pointer is meaningless
 * once the program has closed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "file_io.h"

typedef struct {
    int   id;
    char  name[50];
    char  category[30];
    float price;
    int   quantity;
    char  expiry[11];
} ProductRecord;

Product *loadProducts(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (!fp)
        return NULL;                 /* first run: no file yet, start empty */

    Product *head = NULL;
    Product *tail = NULL;
    ProductRecord rec;

    while (fread(&rec, sizeof rec, 1, fp) == 1) {
        Product *p = malloc(sizeof *p);
        if (!p) {
            printf("Out of memory while loading products.\n");
            break;
        }

        /* make sure text fields are always terminated, even if the file is damaged */
        rec.name[sizeof rec.name - 1]         = '\0';
        rec.category[sizeof rec.category - 1] = '\0';
        rec.expiry[sizeof rec.expiry - 1]     = '\0';

        p->id       = rec.id;
        p->price    = rec.price;
        p->quantity = rec.quantity;
        strcpy(p->name, rec.name);
        strcpy(p->category, rec.category);
        strcpy(p->expiry, rec.expiry);
        p->next = NULL;

        if (!head) head = p;
        else       tail->next = p;
        tail = p;
    }

    fclose(fp);
    return head;
}

int saveProducts(const Product *head, const char *path)
{
    /* write to a temporary file first so a failed save cannot wreck the old data */
    char tmpPath[256];
    snprintf(tmpPath, sizeof tmpPath, "%s.tmp", path);

    FILE *fp = fopen(tmpPath, "wb");
    if (!fp) {
        printf("Error: could not save products. Does the \"data\" folder exist?\n");
        return 0;
    }

    int ok = 1;
    for (const Product *p = head; p && ok; p = p->next) {
        ProductRecord rec;
        memset(&rec, 0, sizeof rec);
        rec.id       = p->id;
        rec.price    = p->price;
        rec.quantity = p->quantity;
        strcpy(rec.name, p->name);
        strcpy(rec.category, p->category);
        strcpy(rec.expiry, p->expiry);

        if (fwrite(&rec, sizeof rec, 1, fp) != 1)
            ok = 0;
    }

    if (fclose(fp) != 0)
        ok = 0;

    if (!ok) {
        printf("Error: writing to disk failed. Old data was kept.\n");
        remove(tmpPath);
        return 0;
    }

    remove(path);                    /* needed on Windows, where rename() will not overwrite */
    if (rename(tmpPath, path) != 0) {
        printf("Error: could not finish saving products.\n");
        return 0;
    }
    return 1;
}
