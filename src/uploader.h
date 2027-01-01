#ifndef UPLOADER_H
#define UPLOADER_H

#include <stdint.h>

// Sends everything that is waiting in one ThingSpeak request, over HTTPS. Data
// stays pending until ThingSpeak confirms it.
void vUploaderBegin();
void vUploaderUpdate();

void vUploadMarkClimate();
void vUploadMarkWind();

// For the /sensors page
bool bUploadConfigured();         // channel and write key are set
int nLastUploadStatus();         // 200 = success, 0 = nothing sent yet
uint32_t u32LastUploadOkMs();    // millis() of the last success, 0 = none

#endif // UPLOADER_H
