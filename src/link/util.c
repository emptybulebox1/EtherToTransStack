#include <link/util.h>

#include <netinet/ether.h>
#include <pcap/pcap.h>
#include <string.h>
#include <stdio.h>

/*
* return 0 on success. -1 on error
*/
int get_mac_addr(pcap_if_t* device, void* result) {
	if (device && device->addresses && device->addresses->addr
		&& device->addresses->addr->sa_data) {
		void* p = ((void*)device->addresses->addr->sa_data) + 10;
		memcpy(result, (const void*)p, ETH_ALEN);
		return 0;
	}
	return -1;
}

/*
* resolve a received ethernet2 frame,
* used for test code
*/
void get_src_addr(const void* frame, void* result) {
	//get h_source
	memcpy(result, (const void*)(frame + ETH_ALEN), ETH_ALEN);
}

void get_dst_addr(const void* frame, void* result) {
	memcpy(result, (const void*)(frame), ETH_ALEN);
}

void get_payload(const void* frame, int len, void* result) {
	memcpy(result, (const void*)(frame + sizeof(struct ethhdr)), len - 4 - sizeof(struct ethhdr));
}

void print_mac_address(const void* addr) {
	unsigned char* p = (unsigned char*)addr;
	for (int i = 0; i < 6; ++i) {
		printf("%02x:", p[i]);
	}
	printf("\n");
}

int compare_mac_addr(const void* addr1, const void* addr2) {
	for (int i = 0; i < ETH_ALEN; ++i) {
		if (((const unsigned char*)addr1)[i] !=
			((const unsigned char*)addr2)[i]) {
			return 1;
		}
	}
	return 0;
}

int is_broadcast_mac(const void* addr) {
	for (int i = 0; i < ETH_ALEN; ++i) {
		if (((const unsigned char*)addr)[i] != 0xff) {
			//printf("%02x:\n", ((const unsigned char*)addr)[i]);
			return 0;
		}
	}
	return 1;
}