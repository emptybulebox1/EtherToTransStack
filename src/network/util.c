/*
* util.c
* (for network layer)
* support some basic helper function for IP address
* these IP datagram are encapsuled in ethernet2 frame
*/
#include <network/util.h>

#include <pcap/pcap.h>
#include <netinet/ether.h>
#include <netinet/ip.h>
#include <stdio.h>
#include <string.h>


/*
* get ip address, return 0 on success, -1 if error
*/
int get_ip_addr(pcap_if_t* device, void* result) {
	if (device && device->addresses){
		//address list is not null
		pcap_addr_t* pt = device->addresses;
		for (; pt; pt = pt->next) {
			if (pt->addr && pt->addr->sa_family == AF_INET) {
				//so we got ip addr, and first 2 bytes are port number
				//that we shouldnt copy
				memcpy(result, (const void*)(pt->addr->sa_data + 2), 4);
				return 0;
			}
		}
	}
	return -1;
}

/*
* get ip mask address, return 0 on success, -1 if error
*/
int get_ip_mask_addr(pcap_if_t* device, void* result) {
	if (device && device->addresses) {
		//address list is not null
		pcap_addr_t* pt = device->addresses;
		for (; pt; pt = pt->next) {
			if (pt->netmask && pt->addr->sa_family == AF_INET) {
				//so we got ip mask, and first 2 bytes are port number
				//that we shouldnt copy
				memcpy(result, (const void*)(pt->netmask->sa_data + 2), 4);
				return 0;
			}
		}
	}
	return -1;
}

/*
* get checksum(using the same algorithm as a real ip datagram)
* pt----pointer to the beginning of datagram
* len----length of the whole datagram
*/
unsigned short get_checksum(unsigned short* pt, size_t len) {
	unsigned long long sum = 0;
	for (; len > 1; len -= 2, pt++ ) {
		sum += *pt;
	}
	if (len) {
		//remember how a short integer stored in a little-endian machine
		sum += *((unsigned char*)(pt));
	}
	if (sum & (1ll << 63)) {
		printf("checksum overflow!\n");
	}
	for (; sum >> 16; sum = sum >> 16) {
		sum = (sum & 0xffff) + (sum >> 16);
	}
	sum = ~sum;
	return ((unsigned short)sum);
}

/*
* print_ip_addr
* print IP addreess
*/
void print_ip_addr(const void* addr) {
	for (int i = 0; i < 4; ++i) {
		printf("%d.", ((unsigned char*)addr)[i]);
	}
	printf("\n");
}