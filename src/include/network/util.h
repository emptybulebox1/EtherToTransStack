/*
* util.h
* (for network layer)
* support some basic helper function for IP address
* these IP datagram are encapsuled in ethernet2 frame
*/
#include <pcap/pcap.h>
#include <netinet/ether.h>
#include <netinet/ip.h>

/*
* get ip address, return 0 on success, -1 if error
*/
int get_ip_addr(pcap_if_t* device, void*result);

/*
* get ip mask address, return 0 on success, -1 if error
*/
int get_ip_mask_addr(pcap_if_t* device, void* result);

/*
* get checksum(using the same algorithm as a real ip datagram)
* pt----pointer to the beginning of datagram
* len----length of the whole datagram
*/
unsigned short get_checksum(unsigned short* pt, size_t len);

/*
* print_ip_addr
* print IP addreess
*/
void print_ip_addr(const void* addr);