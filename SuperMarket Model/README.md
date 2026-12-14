# Supermarket Inventory Management System (C)

A console program for running a small supermarket: stock management, billing with
receipts, reports, and user accounts with admin / cashier roles.

## How to build and run

Open a terminal **in this folder** (the program looks for the `data` folder here).

    make          # builds the program called "inventory"
    ./inventory   # Windows: inventory.exe

No `make`? Compile by hand:

    gcc -Wall -Wextra -std=c11 *.c -o inventory

**First login:** username `admin`, password `admin123`.
Change it right away from the menu ("Change my password").

## Features

**Admin**
- Manage products: add, view, search (by ID or name), update, delete, sort (name, price, quantity)
- Billing / checkout
- Reports: low stock, expiry, daily sales (can be saved to a file)
- Manage users: add / remove admins and cashiers
- Change own password

**Cashier**
- Billing / checkout, search product, view stock, change own password

**Billing rules** (easy to change at the top of `billing.c`)
- 13% VAT, applied after discount
- 5% discount when the subtotal is Rs. 5000 or more
- Expired products cannot be sold; the quantity cannot exceed the stock
- Stock is deducted and the sale is logged only after the sale is confirmed

## Files

| File | Purpose |
|------|---------|
| `main.c` | Entry point, login, all menus |
| `product.c/.h` | Linked-list product operations |
| `billing.c/.h` | Cart, discount, VAT, receipt, sales log |
| `report.c/.h` | Low-stock, expiry and daily sales reports |
| `auth.c/.h` | Login, users, password change |
| `file_io.c/.h` | Save / load products (binary file) |
| `utils.c/.h` | Safe input helpers, date, screen helpers |
| `Makefile` | Build instructions |
| `data/` | `products.dat`, `users.txt`, `sales.txt`, `report_*.txt` |

## Design notes (useful for the viva)

- Products are kept in a **singly linked list** (`malloc` / `free`), sorted by relinking nodes.
- Products are saved to a binary file; the `next` pointer is never written, because a
  pointer means nothing after the program ends.
- Saving writes a temporary file first, so a failed save cannot destroy old data.
- All input goes through `getInt` / `getFloat` / `getString`, which validate and re-ask,
  so wrong input cannot crash the program.
- Passwords are stored as a hash, not plain text. The hash is simple (djb2) and is not
  real security; real systems use salted hashes such as bcrypt.
- Money uses `double` rounded to 2 decimals. A real system would store integer paisa.

## Known limitations

- Passwords are typed visibly (hiding input is not portable in standard C).
- One user at a time; no file locking.
- A product's name search returns the first match only.
