#ifndef UPLOADER_H
#define UPLOADER_H

#include <stdint.h>
#include <upload_log.h>

// Sends everything that is waiting in one ThingSpeak request, over HTTPS. Data
// stays pending until ThingSpeak confirms it.
void vUploaderBegin();
void vUploaderUpdate();

void vUploadMarkClimate();
void vUploadMarkWind();
void vUploadMarkRain();

// For the /sensors page
bool bUploadConfigured();         // channel and write key are set
int nLastUploadStatus();         // 200 = success, 0 = nothing sent yet
int nLastLogStatus();            // HTTP status of the last rain log upload, 0 = none
const TUploadLog &stUploadLog(); // the last attempts, kept over restarts but not power cuts
uint32_t u32LastUploadOkMs();    // millis() of the last success, 0 = none

#endif // UPLOADER_H
