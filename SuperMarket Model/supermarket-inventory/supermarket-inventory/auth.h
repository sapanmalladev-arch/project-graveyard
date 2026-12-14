#ifndef AUTH_H
#define AUTH_H

typedef enum { ROLE_NONE = 0, ROLE_ADMIN, ROLE_CASHIER } Role;

/* Prompts for credentials. Copies the username into usernameOut on success.
 * Returns ROLE_NONE if the login fails. */
Role login(char *usernameOut, int size);

void manageUsers(void);                    /* admin only: add/remove cashiers */
void changePassword(const char *username);

#endif
