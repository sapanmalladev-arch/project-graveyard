/*
 * utils.c - safe input helpers, date helper, screen helpers
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#include "utils.h"

/* Reads one line safely. Strips the newline and discards any extra
 * characters that did not fit. Returns 0 on end-of-input. */
static int readLine(char *buf, int size)
{
    if (!fgets(buf, size, stdin))
        return 0;

    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
        buf[len - 1] = '\0';
    } else {
        int c;
        while ((c = getchar()) != '\n' && c != EOF)
            ;                                   /* throw away the rest */
    }
    return 1;
}

static void inputClosed(void)
{
    printf("\nInput closed. Exiting.\n");
    exit(EXIT_FAILURE);
}

int getInt(const char *prompt, int min, int max)
{
    char line[64];
    while (1) {
        printf("%s", prompt);
        if (!readLine(line, (int)sizeof line))
            inputClosed();

        char *end;
        long v = strtol(line, &end, 10);
        while (isspace((unsigned char)*end))
            end++;

        if (end == line || *end != '\0' || v < min || v > max) {
            printf("Invalid input. Enter a whole number from %d to %d.\n", min, max);
            continue;
        }
        return (int)v;
    }
}

float getFloat(const char *prompt, float min, float max)
{
    char line[64];
    while (1) {
        printf("%s", prompt);
        if (!readLine(line, (int)sizeof line))
            inputClosed();

        char *end;
        double v = strtod(line, &end);
        while (isspace((unsigned char)*end))
            end++;

        if (end == line || *end != '\0' || v < min || v > max) {
            printf("Invalid input. Enter a number from %.2f to %.2f.\n", min, max);
            continue;
        }
        return (float)v;
    }
}

void getString(const char *prompt, char *buffer, int size)
{
    while (1) {
        printf("%s", prompt);
        if (!readLine(buffer, size))
            inputClosed();

        if (buffer[0] == '\0') {
            printf("Input cannot be empty.\n");
            continue;
        }
        return;
    }
}

void getCurrentDate(char *buffer)
{
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    strftime(buffer, 11, "%Y-%m-%d", t);
}

void clearScreen(void)
{
#ifdef _WIN32
    system("cls");
#else
    system("clear");
#endif
}

void pauseScreen(void)
{
    char dummy[8];
    printf("\nPress Enter to continue...");
    if (!readLine(dummy, (int)sizeof dummy))
        inputClosed();
}
