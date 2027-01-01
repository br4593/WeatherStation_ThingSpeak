#ifndef NETWORK_H
#define NETWORK_H

// Only initial provisioning and the physical button open a setup portal.
void vNetworkBegin();
// True when the normal station services are available outside the portal.
bool bNetworkOnline();
// Reconnects after a drop and handles the config button.
void vNetworkUpdate();

#endif // NETWORK_H
