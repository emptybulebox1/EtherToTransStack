#include <link/device.h>
#include <link/packetio.h>
#include <pcap/pcap.h>
#include <pthread.h>
#include <string.h>
#include <stdlib.h>
#include <link/util.h>
#include <network/util.h>

pcap_if_t   *initdevs;
pcap_if_t	*add_devs[MAX_DEVICES];//added by function addDevice
int			add_dev_cnt = 0;//counter for addDevive
pcap_t*		add_handles[MAX_DEVICES];//added 会话
pthread_t	add_dev_thread[MAX_DEVICES];

unsigned char add_dev_mac[MAX_DEVICES][6];//for lab2 use
/**
* Init pcap devices
* return 0 on success, other on error
**/
int initDevice() {
	//after this we get all devices on a ns with list initdevs
	//often used to show initial network interface in a test case
	char errbuf[MAX_LINE];
	if (pcap_findalldevs(&initdevs, errbuf) != 0) {
		printf("Error in  pcap_findalldevs: %s\n", errbuf);
		exit(0);
	}
	for (pcap_if_t* d = initdevs; d; d = d->next) {
		//printf("Devide name: %s\n", d->name);
		if (!(d && d->addresses && d->addresses->addr
			&& d->addresses->addr->sa_data)) continue;
#ifdef DEBUG
		unsigned char* p = 
		(unsigned char*)(((void*)d->addresses->addr->sa_data) + 10);
		printf("Device mac addr: %02x %02x %02x %02x %02x %02x\n",
			p[0], p[1], p[2], p[3], p[4], p[5]);
#endif // DEBUG
	}
	if (init_mutex() == -1) {
		printf("Error in  init_mutex\n");
		exit(0);
	}
	return 0;
}

/**
* Add a device to the library for sending / receiving packets .
*
* @param device Name of network device to send / receive packet on.
* @return A non - negative _device - ID_ on success , -1 on error .
*/
int addDevice(const char* device) {
	//add a session
	pcap_t* handle;
	char errbuf[MAX_LINE];
	int len = 0;
	if (device == NULL) {
		printf("Error with null device\n");
		exit(0);
	}
	len = strlen(device);
	if (len == 0 || len >= MAX_LINE) {
		printf("Error with device name\n");
		exit(0);
	}
	//在初始化的initdev中找到要添加的设备
	//staticly
	for (pcap_if_t* d = initdevs; d; d = d->next) {
		if (strcmp(d->name, device) == 0) {
			add_devs[add_dev_cnt] = d;
			break;
		}
	}
	/*
	* in lab2 we need to know mac address so that an arp datagram can be sent
	*/
	if (get_mac_addr(add_devs[add_dev_cnt], (void*)add_dev_mac[add_dev_cnt]) < 0) {
		printf("Error with get_mac_addr in addDevice\n");
		exit(0);
	}
	if ((handle = pcap_open_live(device, 65536, 0, 1000, errbuf)) == NULL) {
		printf("Error wirh pcap_open_live in addDevice\n");
		exit(0);
	}

	add_handles[add_dev_cnt] = handle;
	pthread_create(&add_dev_thread[add_dev_cnt],
		NULL, &start_capture_pthread, (void*)(long)(add_dev_cnt));
	return add_dev_cnt++;
}
/**
* Find a device added by ‘addDevice ‘.
*
* @param device Name of the network device .
* @return A non - negative _device - ID_ on success , -1 if no such device
* was found .
*/
int findDevice(const char* device) {
	if (device == NULL) {
		printf("device is NULL\n");
		return -1;
	}
	for (int i = 0; i < add_dev_cnt; ++i) {
		if (strcmp(device, add_devs[i]->name) == 0) {
			return i;
		}
	}
	return -1;
}