/*
 * Supermarket Inventory Management System
 * main.c - entry point, GUI web launcher (default), and optional CLI mode
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "product.h"
#include "billing.h"
#include "report.h"
#include "auth.h"
#include "file_io.h"
#include "utils.h"
#include "web_server.h"

#define PRODUCTS_FILE      "data/products.dat"
#define MAX_LOGIN_ATTEMPTS 3

/* ---------- menu prototypes ---------- */
static void runConsoleMode(Product **head);
static void adminMenu(Product **head, const char *user);
static void cashierMenu(Product **head, const char *user);
static void productMenu(Product **head);
static void searchMenu(Product *head);
static void sortMenu(Product **head);
static void reportMenu(Product *head);

static void initAppDirectory(void)
{
    char exePath[MAX_PATH];
    DWORD len = GetModuleFileNameA(NULL, exePath, sizeof exePath);
    if (len > 0 && len < sizeof exePath) {
        char *slash = strrchr(exePath, '\\');
        if (!slash) slash = strrchr(exePath, '/');
        if (slash) {
            *slash = '\0';
            SetCurrentDirectoryA(exePath);
        }
    }
    CreateDirectoryA("data", NULL);
}

/* ================================================================
 * main
 * ================================================================ */
int main(int argc, char **argv)
{
    initAppDirectory();

    int cliMode = 0;
    int noBrowser = 0;
    int preferredPort = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--cli") == 0)
            cliMode = 1;
        else if (strcmp(argv[i], "--no-browser") == 0)
            noBrowser = 1;
        else if (strncmp(argv[i], "--port=", 7) == 0)
            preferredPort = atoi(argv[i] + 7);
    }

    Product *head = loadProducts(PRODUCTS_FILE);
    int exitCode = 0;

    if (cliMode) {
        AllocConsole();
        freopen("CONIN$", "r", stdin);
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
        runConsoleMode(&head);
    } else {
        exitCode = runWebServer(&head, PRODUCTS_FILE, preferredPort, noBrowser);
    }

    saveProducts(head, PRODUCTS_FILE);
    freeProducts(&head);
    return exitCode;
}

static void runConsoleMode(Product **head)
{
    char username[30];
    int running = 1;

    while (running) {
        clearScreen();
        printf("=====================================\n");
        printf("   SUPERMARKET INVENTORY SYSTEM\n");
        printf("=====================================\n");
        printf("1. Login\n");
        printf("0. Exit\n");

        int choice = getInt("Choice: ", 0, 1);
        if (choice == 0) {
            running = 0;
            continue;
        }

        Role role = ROLE_NONE;
        for (int attempt = 1; attempt <= MAX_LOGIN_ATTEMPTS && role == ROLE_NONE; attempt++) {
            role = login(username, (int)sizeof username);
            if (role == ROLE_NONE)
                printf("Invalid username or password. %d attempt(s) left.\n",
                       MAX_LOGIN_ATTEMPTS - attempt);
        }

        if (role == ROLE_ADMIN) {
            adminMenu(head, username);
        } else if (role == ROLE_CASHIER) {
            cashierMenu(head, username);
        } else {
            printf("Too many failed attempts.\n");
            pauseScreen();
        }

        saveProducts(*head, PRODUCTS_FILE);   /* save on every logout */
    }

    saveProducts(*head, PRODUCTS_FILE);
    printf("Data saved. Goodbye!\n");
}

/* ================================================================
 * Admin menu
 * ================================================================ */
static void adminMenu(Product **head, const char *user)
{
    int choice;
    do {
        clearScreen();
        printf("=== ADMIN MENU (logged in as %s) ===\n", user);
        printf("1. Manage products\n");
        printf("2. Billing / checkout\n");
        printf("3. Reports\n");
        printf("4. Manage users\n");
        printf("5. Change my password\n");
        printf("0. Logout\n");

        choice = getInt("Choice: ", 0, 5);
        switch (choice) {
            case 1: productMenu(head);                 break;
            case 2: startBilling(*head, user);
                    saveProducts(*head, PRODUCTS_FILE);
                    pauseScreen();                     break;
            case 3: reportMenu(*head);                 break;
            case 4: manageUsers();                     break;
            case 5: changePassword(user);              break;
            case 0: printf("Logging out...\n");        break;
        }
    } while (choice != 0);
}

/* ================================================================
 * Cashier menu
 * ================================================================ */
static void cashierMenu(Product **head, const char *user)
{
    int choice;
    do {
        clearScreen();
        printf("=== CASHIER MENU (logged in as %s) ===\n", user);
        printf("1. Billing / checkout\n");
        printf("2. Search product\n");
        printf("3. View stock\n");
        printf("4. Change my password\n");
        printf("0. Logout\n");

        choice = getInt("Choice: ", 0, 4);
        switch (choice) {
            case 1: startBilling(*head, user);
                    saveProducts(*head, PRODUCTS_FILE);
                    pauseScreen();                     break;
            case 2: searchMenu(*head);                 break;
            case 3: viewProducts(*head);
                    pauseScreen();                     break;
            case 4: changePassword(user);              break;
            case 0: printf("Logging out...\n");        break;
        }
    } while (choice != 0);
}

/* ================================================================
 * Admin sub-menu: product management
 * ================================================================ */
static void productMenu(Product **head)
{
    int choice;
    do {
        clearScreen();
        printf("=== MANAGE PRODUCTS ===\n");
        printf("1. Add product\n");
        printf("2. View all products\n");
        printf("3. Search product\n");
        printf("4. Update product\n");
        printf("5. Delete product\n");
        printf("6. Sort products\n");
        printf("0. Back\n");

        choice = getInt("Choice: ", 0, 6);
        switch (choice) {
            case 1: addProduct(head);
                    saveProducts(*head, PRODUCTS_FILE);
                    pauseScreen();                     break;
            case 2: viewProducts(*head);
                    pauseScreen();                     break;
            case 3: searchMenu(*head);                 break;
            case 4: updateProduct(*head);
                    saveProducts(*head, PRODUCTS_FILE);
                    pauseScreen();                     break;
            case 5: deleteProduct(head);
                    saveProducts(*head, PRODUCTS_FILE);
                    pauseScreen();                     break;
            case 6: sortMenu(head);                    break;
            case 0:                                    break;
        }
    } while (choice != 0);
}

/* ================================================================
 * Shared sub-menu: search (admin and cashier)
 * ================================================================ */
static void searchMenu(Product *head)
{
    int choice;
    do {
        clearScreen();
        printf("=== SEARCH PRODUCT ===\n");
        printf("1. Search by ID\n");
        printf("2. Search by name\n");
        printf("0. Back\n");

        choice = getInt("Choice: ", 0, 2);
        if (choice == 1) {
            int id = getInt("Enter product ID: ", 1, 999999);
            Product *p = searchById(head, id);
            if (p) printProduct(p);
            else   printf("No product with ID %d.\n", id);
            pauseScreen();
        } else if (choice == 2) {
            char name[50];
            getString("Enter product name: ", name, (int)sizeof name);
            Product *p = searchByName(head, name);
            if (p) printProduct(p);
            else   printf("No product named \"%s\".\n", name);
            pauseScreen();
        }
    } while (choice != 0);
}

/* ================================================================
 * Admin sub-menu: sort
 * ================================================================ */
static void sortMenu(Product **head)
{
    int choice;
    do {
        clearScreen();
        printf("=== SORT PRODUCTS ===\n");
        printf("1. By name (A-Z)\n");
        printf("2. By price (low to high)\n");
        printf("3. By quantity (low to high)\n");
        printf("0. Back\n");

        choice = getInt("Choice: ", 0, 3);
        if (choice != 0) {
            sortProducts(head, (SortKey)choice);   /* 1,2,3 match the SortKey enum */
            viewProducts(*head);
            pauseScreen();
        }
    } while (choice != 0);
}

/* ================================================================
 * Admin sub-menu: reports
 * ================================================================ */
static void reportMenu(Product *head)
{
    int choice;
    do {
        clearScreen();
        printf("=== REPORTS ===\n");
        printf("1. Low-stock report\n");
        printf("2. Expiry report\n");
        printf("3. Daily sales report\n");
        printf("0. Back\n");

        choice = getInt("Choice: ", 0, 3);
        switch (choice) {
            case 1: {
                int threshold = getInt("Show items with quantity at or below: ", 0, 100000);
                lowStockReport(head, threshold);
                pauseScreen();
                break;
            }
            case 2: {
                int days = getInt("Show items expiring within how many days? ", 0, 3650);
                expiryReport(head, days);
                pauseScreen();
                break;
            }
            case 3:
                dailySalesReport();
                pauseScreen();
                break;
            case 0:
                break;
        }
    } while (choice != 0);
}
