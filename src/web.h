#ifndef WEB_H
#define WEB_H

// Port 80. Open to everyone: the dashboard (/) and the readings (/sensors, /api/v1/...). Behind the admin
// login: calibration (/debug), /devices, /config, /system and /update (firmware).
void vWebBegin();
void vWebUpdate();
void vWebStop();

#endif // WEB_H
