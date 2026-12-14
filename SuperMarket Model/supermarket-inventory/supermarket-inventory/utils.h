#ifndef UTILS_H
#define UTILS_H

int   getInt(const char *prompt, int min, int max);
float getFloat(const char *prompt, float min, float max);
void  getString(const char *prompt, char *buffer, int size);
void  getCurrentDate(char *buffer);        /* writes "YYYY-MM-DD" (11 bytes) */
void  clearScreen(void);
void  pauseScreen(void);

#endif
