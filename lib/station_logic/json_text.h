#ifndef JSON_TEXT_H
#define JSON_TEXT_H

#include <stddef.h>

// Makes a text safe between the quotes of a JSON string. A text that does not fit is cut
// off, never in the middle of an escape.
void vJsonEscape(const char *szText, char *szOut, size_t nSize);

#endif // JSON_TEXT_H
