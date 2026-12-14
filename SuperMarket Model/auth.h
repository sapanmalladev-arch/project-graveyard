#ifndef AUTH_H
#define AUTH_H

#include <stddef.h>

#define AUTH_MAX_USERS 50
#define AUTH_NAME_LEN  30

typedef enum { ROLE_NONE = 0, ROLE_ADMIN, ROLE_CASHIER } Role;

typedef struct {
    char username[AUTH_NAME_LEN];
    Role role;
} UserInfo;

/* Prompts for credentials. Copies the username into usernameOut on success.
 * Returns ROLE_NONE if the login fails. */
Role login(char *usernameOut, int size);

void manageUsers(void);                    /* admin only: add/remove cashiers */
void changePassword(const char *username);

/* Non-interactive API helpers for web UI */
int  authIsFirstRun(void);
Role authVerify(const char *username, const char *password, char *usernameOut, int size);
int  authListUsers(UserInfo *out, int max);
int  authAddUser(const char *username, const char *password, Role role,
                 char *errOut, size_t errSize);
int  authRemoveUser(const char *username, char *errOut, size_t errSize);
int  authChangePassword(const char *username, const char *oldPass, const char *newPass,
                        char *errOut, size_t errSize);

#endif
