/*
* device.h
* (for ip layer)
*/
#include <link/device.h>
extern unsigned int add_device_ipaddr[MAX_DEVICES];
extern unsigned int add_device_ipmask[MAX_DEVICES];
/*
* get devices ip addr by id
* return 0 on success, -1 on error
*/
int getDeviceIPAddress(int id);