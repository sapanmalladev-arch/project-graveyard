#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include "product.h"

/* Starts the local HTTP server, opens the app window (unless noBrowser != 0),
 * and serves requests until the window closes or shutdown is requested.
 * Returns 0 on clean exit, 1 on startup failure. */
int runWebServer(Product **head, const char *productsFile,
                 int preferredPort, int noBrowser);

#endif
