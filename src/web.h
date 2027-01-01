#ifndef WEB_H
#define WEB_H

// Port 80: /sensors, /config and /update (firmware), all behind the web login.
void vWebBegin();
void vWebUpdate();
void vWebStop();

#endif // WEB_H
