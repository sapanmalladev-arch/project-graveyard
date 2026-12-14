#ifndef FILE_IO_H
#define FILE_IO_H

#include "product.h"

/* Returns the head of a linked list (NULL if file missing or empty). */
Product *loadProducts(const char *path);

/* Returns 1 on success, 0 on failure. */
int saveProducts(const Product *head, const char *path);

#endif
