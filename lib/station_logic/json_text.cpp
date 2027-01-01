#include "json_text.h"

#include <stdio.h>
#include <string.h>

void vJsonEscape(const char *szText, char *szOut, size_t nSize) {
  size_t nUsed = 0;
  for (; *szText != '\0'; szText++) {
    const unsigned char u8Char = static_cast<unsigned char>(*szText);
    char szPart[8] = {*szText, '\0'};
    if (u8Char < 0x20) {
      snprintf(szPart, sizeof(szPart), "\\u%04x", u8Char);
    } else if (u8Char == '"' || u8Char == '\\') {
      szPart[0] = '\\';
      szPart[1] = *szText;
      szPart[2] = '\0';
    }
    const size_t nPart = strlen(szPart);
    if (nUsed + nPart + 1 > nSize) {
      break;
    }
    memcpy(szOut + nUsed, szPart, nPart);
    nUsed += nPart;
  }
  szOut[nUsed] = '\0';
}
