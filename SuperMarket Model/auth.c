/*
 * auth.c - login, user management, password change
 *
 * Users are stored in data/users.txt, one per line:
 *     username  passwordHash  role        (role: 1 = admin, 2 = cashier)
 * Passwords are never stored as plain text, only as a hash. This is fine for
 * a course project but is NOT real security (the hash is simple on purpose).
 * On the very first run a default admin is created: admin / admin123
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "auth.h"
#include "utils.h"

#define USERS_FILE   "data/users.txt"
#define MAX_USERS    50
#define NAME_LEN     30
#define MIN_NAME_LEN 3
#define MIN_PASS_LEN 4

typedef struct {
    char         username[NAME_LEN];
    unsigned int hash;
    Role         role;
} User;

/* ---------------- helpers ---------------- */

/* djb2 string hash */
static unsigned int hashPassword(const char *s)
{
    unsigned int h = 5381;
    while (*s)
        h = h * 33 + (unsigned char)*s++;
    return h;
}

static const char *roleName(Role r)
{
    return r == ROLE_ADMIN ? "Admin" : "Cashier";
}

static int loadUsers(User *users, int max)
{
    FILE *fp = fopen(USERS_FILE, "r");
    if (!fp)
        return 0;

    int n = 0, role;
    char name[NAME_LEN];
    unsigned int hash;

    while (n < max && fscanf(fp, "%29s %x %d", name, &hash, &role) == 3) {
        if (role != ROLE_ADMIN && role != ROLE_CASHIER)
            continue;                              /* skip damaged lines */
        strcpy(users[n].username, name);
        users[n].hash = hash;
        users[n].role = (Role)role;
        n++;
    }
    fclose(fp);
    return n;
}

static int saveUsers(const User *users, int n)
{
    FILE *fp = fopen(USERS_FILE, "w");
    if (!fp) {
        printf("Error: could not save users. Does the \"data\" folder exist?\n");
        return 0;
    }
    for (int i = 0; i < n; i++)
        fprintf(fp, "%s %x %d\n", users[i].username, users[i].hash, (int)users[i].role);
    fclose(fp);
    return 1;
}

static int findUser(const User *users, int n, const char *name)
{
    for (int i = 0; i < n; i++)
        if (strcmp(users[i].username, name) == 0)
            return i;
    return -1;
}

static int countAdmins(const User *users, int n)
{
    int c = 0;
    for (int i = 0; i < n; i++)
        if (users[i].role == ROLE_ADMIN)
            c++;
    return c;
}

/* Creates admin/admin123 if there are no users yet. Returns the user count. */
static int ensureDefaultAdmin(User *users, int max)
{
    int n = loadUsers(users, max);
    if (n > 0)
        return n;

    strcpy(users[0].username, "admin");
    users[0].hash = hashPassword("admin123");
    users[0].role = ROLE_ADMIN;

    if (saveUsers(users, 1)) {
        printf("First run: default admin created (username: admin, password: admin123).\n");
        printf("Please change this password after logging in.\n\n");
    }
    return 1;
}

/* usernames: 3-29 characters, no spaces */
static int validUsername(const char *s)
{
    size_t len = strlen(s);
    if (len < MIN_NAME_LEN || len >= NAME_LEN)
        return 0;
    for (; *s; s++)
        if (*s == ' ' || *s == '\t')
            return 0;
    return 1;
}

/* ---------------- public functions ---------------- */

Role login(char *usernameOut, int size)
{
    User users[MAX_USERS];
    int n = ensureDefaultAdmin(users, MAX_USERS);

    char name[NAME_LEN], pass[NAME_LEN];
    printf("--- LOGIN ---\n");
    getString("Username: ", name, (int)sizeof name);
    getString("Password: ", pass, (int)sizeof pass);

    int i = findUser(users, n, name);
    if (i >= 0 && users[i].hash == hashPassword(pass)) {
        snprintf(usernameOut, (size_t)size, "%s", users[i].username);
        return users[i].role;
    }
    return ROLE_NONE;
}

void manageUsers(void)
{
    User users[MAX_USERS];
    int choice;

    do {
        int n = loadUsers(users, MAX_USERS);

        clearScreen();
        printf("=== MANAGE USERS ===\n");
        printf("1. List users\n");
        printf("2. Add user\n");
        printf("3. Remove user\n");
        printf("0. Back\n");

        choice = getInt("Choice: ", 0, 3);

        if (choice == 1) {
            printf("\n%-4s %-20s %-8s\n", "No.", "Username", "Role");
            printf("-----------------------------------\n");
            for (int i = 0; i < n; i++)
                printf("%-4d %-20s %-8s\n", i + 1, users[i].username, roleName(users[i].role));
            pauseScreen();

        } else if (choice == 2) {
            if (n >= MAX_USERS) {
                printf("User limit (%d) reached.\n", MAX_USERS);
                pauseScreen();
                continue;
            }

            char name[NAME_LEN], pass[NAME_LEN];
            getString("New username (no spaces): ", name, (int)sizeof name);
            if (!validUsername(name)) {
                printf("Username must be %d-%d characters with no spaces.\n",
                       MIN_NAME_LEN, NAME_LEN - 1);
            } else if (findUser(users, n, name) >= 0) {
                printf("That username already exists.\n");
            } else {
                int role = getInt("Role (1 = Admin, 2 = Cashier): ", 1, 2);
                getString("Password: ", pass, (int)sizeof pass);
                if (strlen(pass) < MIN_PASS_LEN) {
                    printf("Password must be at least %d characters.\n", MIN_PASS_LEN);
                } else {
                    strcpy(users[n].username, name);
                    users[n].hash = hashPassword(pass);
                    users[n].role = (Role)role;
                    if (saveUsers(users, n + 1))
                        printf("User \"%s\" added as %s.\n", name, roleName((Role)role));
                }
            }
            pauseScreen();

        } else if (choice == 3) {
            char name[NAME_LEN];
            getString("Username to remove: ", name, (int)sizeof name);
            int i = findUser(users, n, name);

            if (i < 0) {
                printf("No such user.\n");
            } else if (users[i].role == ROLE_ADMIN && countAdmins(users, n) == 1) {
                printf("Cannot remove the last admin.\n");
            } else if (getInt("Really remove this user? (1 = yes, 0 = no): ", 0, 1) == 1) {
                for (int j = i; j < n - 1; j++)
                    users[j] = users[j + 1];
                if (saveUsers(users, n - 1))
                    printf("User removed.\n");
            } else {
                printf("Cancelled.\n");
            }
            pauseScreen();
        }
    } while (choice != 0);
}

void changePassword(const char *username)
{
    User users[MAX_USERS];
    int n = loadUsers(users, MAX_USERS);
    int i = findUser(users, n, username);

    printf("=== CHANGE PASSWORD ===\n");
    if (i < 0) {
        printf("User not found.\n");
        pauseScreen();
        return;
    }

    char oldPass[NAME_LEN], newPass[NAME_LEN], again[NAME_LEN];
    getString("Current password: ", oldPass, (int)sizeof oldPass);
    if (users[i].hash != hashPassword(oldPass)) {
        printf("Wrong password.\n");
        pauseScreen();
        return;
    }

    getString("New password: ", newPass, (int)sizeof newPass);
    if (strlen(newPass) < MIN_PASS_LEN) {
        printf("Password must be at least %d characters.\n", MIN_PASS_LEN);
        pauseScreen();
        return;
    }
    getString("Repeat new password: ", again, (int)sizeof again);
    if (strcmp(newPass, again) != 0) {
        printf("Passwords do not match. Nothing changed.\n");
        pauseScreen();
        return;
    }

    users[i].hash = hashPassword(newPass);
    if (saveUsers(users, n))
        printf("Password changed.\n");
    pauseScreen();
}

/* ---------------- non-interactive API helpers ---------------- */

int authIsFirstRun(void)
{
    User users[MAX_USERS];
    return loadUsers(users, MAX_USERS) == 0;
}

Role authVerify(const char *username, const char *password, char *usernameOut, int size)
{
    if (!username || !password)
        return ROLE_NONE;

    User users[MAX_USERS];
    int n = ensureDefaultAdmin(users, MAX_USERS);
    int i = findUser(users, n, username);
    if (i >= 0 && users[i].hash == hashPassword(password)) {
        if (usernameOut && size > 0)
            snprintf(usernameOut, (size_t)size, "%s", users[i].username);
        return users[i].role;
    }
    return ROLE_NONE;
}

int authListUsers(UserInfo *out, int max)
{
    User users[MAX_USERS];
    int n = ensureDefaultAdmin(users, MAX_USERS);
    int count = n < max ? n : max;
    for (int i = 0; i < count; i++) {
        snprintf(out[i].username, sizeof out[i].username, "%s", users[i].username);
        out[i].role = users[i].role;
    }
    return count;
}

int authAddUser(const char *username, const char *password, Role role,
                char *errOut, size_t errSize)
{
    User users[MAX_USERS];
    int n = ensureDefaultAdmin(users, MAX_USERS);
    if (n >= MAX_USERS) {
        snprintf(errOut, errSize, "User limit (%d) reached.", MAX_USERS);
        return 0;
    }
    if (!username || !validUsername(username)) {
        snprintf(errOut, errSize, "Username must be %d-%d characters with no spaces.",
                 MIN_NAME_LEN, NAME_LEN - 1);
        return 0;
    }
    if (findUser(users, n, username) >= 0) {
        snprintf(errOut, errSize, "That username already exists.");
        return 0;
    }
    if (role != ROLE_ADMIN && role != ROLE_CASHIER) {
        snprintf(errOut, errSize, "Invalid role.");
        return 0;
    }
    if (!password || strlen(password) < MIN_PASS_LEN) {
        snprintf(errOut, errSize, "Password must be at least %d characters.", MIN_PASS_LEN);
        return 0;
    }

    snprintf(users[n].username, sizeof users[n].username, "%s", username);
    users[n].hash = hashPassword(password);
    users[n].role = role;
    if (!saveUsers(users, n + 1)) {
        snprintf(errOut, errSize, "Could not save users file.");
        return 0;
    }
    return 1;
}

int authRemoveUser(const char *username, char *errOut, size_t errSize)
{
    User users[MAX_USERS];
    int n = loadUsers(users, MAX_USERS);
    int i = username ? findUser(users, n, username) : -1;
    if (i < 0) {
        snprintf(errOut, errSize, "No such user.");
        return 0;
    }
    if (users[i].role == ROLE_ADMIN && countAdmins(users, n) == 1) {
        snprintf(errOut, errSize, "Cannot remove the last admin.");
        return 0;
    }
    for (int j = i; j < n - 1; j++)
        users[j] = users[j + 1];
    if (!saveUsers(users, n - 1)) {
        snprintf(errOut, errSize, "Could not save users file.");
        return 0;
    }
    return 1;
}

int authChangePassword(const char *username, const char *oldPass, const char *newPass,
                       char *errOut, size_t errSize)
{
    User users[MAX_USERS];
    int n = loadUsers(users, MAX_USERS);
    int i = username ? findUser(users, n, username) : -1;
    if (i < 0) {
        snprintf(errOut, errSize, "User not found.");
        return 0;
    }
    if (!oldPass || users[i].hash != hashPassword(oldPass)) {
        snprintf(errOut, errSize, "Wrong current password.");
        return 0;
    }
    if (!newPass || strlen(newPass) < MIN_PASS_LEN) {
        snprintf(errOut, errSize, "New password must be at least %d characters.", MIN_PASS_LEN);
        return 0;
    }
    users[i].hash = hashPassword(newPass);
    if (!saveUsers(users, n)) {
        snprintf(errOut, errSize, "Could not save users file.");
        return 0;
    }
    return 1;
}
