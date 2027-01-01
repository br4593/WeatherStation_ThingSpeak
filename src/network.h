#ifndef NETWORK_H
#define NETWORK_H

// Connects with the saved WiFi details, or opens the setup portal. The first setup
// also asks for a web login, and is not finished without one. Restarts the
// station if the portal times out, so a slow router cannot leave it stuck there.
void vNetworkBegin();
// Reconnects after a drop and handles the config button.
void vNetworkUpdate();

#endif // NETWORK_H
