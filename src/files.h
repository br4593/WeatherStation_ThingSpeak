#ifndef FILES_H
#define FILES_H

#include <stddef.h>

// The file area in flash. Besides the rain log it holds two small files.
bool bFilesBegin(); // formats the area on first use, which takes a few seconds
// The previous content stays valid until the new content is complete, also in a power cut.
bool bFileSave(const char *szPath, const void *pData, size_t nSize);
// False if the file is missing or has another size. The data may then be changed in part.
bool bFileLoad(const char *szPath, void *pData, size_t nSize);

#endif // FILES_H
