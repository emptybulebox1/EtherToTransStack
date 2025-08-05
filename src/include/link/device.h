/**
* @file device .h
* @brief Library supporting network device management .
*/

#include "packetio.h"
#include <pcap/pcap.h>

#define MAX_LINE    256
#define MAX_DEVICES 256
extern pcap_if_t* add_devs[MAX_DEVICES];//added by function addDevice
extern pcap_t* add_handles[MAX_DEVICES];//added »á»°
extern int add_dev_cnt;
extern unsigned char add_dev_mac[MAX_DEVICES][6];//for lab2 use
extern pcap_if_t* initdevs;
/**
* Init pcap devices
* return 0 on success, other on error
**/
int initDevice();

/**
* Add a device to the library for sending / receiving packets .
*
* @param device Name of network device to send / receive packet on.
* @return A non - negative _device - ID_ on success , -1 on error .
*/
int addDevice ( const char * device );
/**
* Find a device added by ¡®addDevice'.
*
* @param device Name of the network device .
* @return A non - negative _device - ID_ on success , -1 if no such device
* was found .
*/
int findDevice ( const char * device ) ;