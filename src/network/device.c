/*
* device.c
* (for ip layer)
*/
#include <link/device.h>
#include <network/util.h>

unsigned int add_device_ipaddr[MAX_DEVICES]; //this ip addr is an unsigned int!!!
unsigned int add_device_ipmask[MAX_DEVICES]; //this ip mask is an unsigned int!!!

int getDeviceIPAddress(int id) {
	if (add_devs[id] == NULL) {
		printf("NULL device at id %d", id);
		return -1;
	}
	if (get_ip_addr(add_devs[id], &add_device_ipaddr[id]) < 0) {
		fprintf(stderr, "Error at getDeviceIPAddress\n");
		return -1;
	}
	if (get_ip_mask_addr(add_devs[id], &add_device_ipmask[id]) < 0) {
		fprintf(stderr, "Error at getDeviceIPAddress\n");
		return -1;
	}
	return 0;
}