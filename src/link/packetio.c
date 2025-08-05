#include <link/packetio.h>
#include <link/device.h>
#include <link/util.h>
#include <pcap/pcap.h>
#include <semaphore.h>
#include <pthread.h>
#include <string.h>
#include <malloc.h>
#include <stdlib.h>
#include <network/util.h>

pthread_mutex_t sendpacket_mutex, callback_mutex;
frameReceiveCallback registered_callback[PROTO_BOUND];

/**
* structure of an ethernet2 frame:
* length = payload(len) + head(sizeof(ethhdr)) + tail(4)(for crc)
* head(src & dst & protocol)
* 
* payload should not larger than 1500
*/
int sendFrame(const void* buf, int len,
	int ethtype, const void* destmac, int id) {
	if (len > 1500) {//ETH_DATA_LEN
		fprintf(stderr, "too large for a ethernetII packet\n");
		return -1;
	}
	int		total_len;
	struct ethhdr	*hdr;
	void	*payload_p, *tail_p;
	char	*packet_buf;
	total_len = len + sizeof(struct ethhdr);

	// modified here
	 if (ethtype != ETH_P_IP) {
		total_len += 4;
	 }

	packet_buf = (char*)malloc(total_len);
	hdr = (struct ethhdr*)packet_buf;
	payload_p = (void*)(packet_buf + sizeof(struct ethhdr));
	tail_p = (void*)(packet_buf + sizeof(struct ethhdr) + len);
	
	memcpy(&hdr->h_dest, destmac, ETH_ALEN);
	// in lab2 there is a more graceful way
	/*
	if (get_mac_addr(add_devs[id], (void*)&hdr->h_source) < 0) {
		fprintf(stderr, "cannot get src mac address\n");
		return -1;
	}*/
	memcpy(&hdr->h_source, add_dev_mac[id], ETH_ALEN);
	hdr->h_proto = htons(ethtype);
	memcpy(payload_p, buf, len);

	if (ethtype != ETH_P_IP) {
		memset(tail_p, 0, 4);
	}
	

	pthread_mutex_lock(&sendpacket_mutex);
	if (pcap_sendpacket(add_handles[id], packet_buf, total_len) < 0) {
		pthread_mutex_unlock(&sendpacket_mutex);
		fprintf(stderr, "Error with pcap_sendpacket\n");
		return -1;
	}
	
	pthread_mutex_unlock(&sendpacket_mutex);
	return 0;
}

/**
* @brief Register a callback function to be called each time an
* Ethernet II frame was received .
*/
int setFrameReceiveCallback(frameReceiveCallback callback, int protocol) {
	//modified in lab2
	if (protocol < 0 || protocol>PROTO_BOUND) {
		fprintf(stderr, "error at setFrameReceiveCallback\n");
		return -1;
	}
	pthread_mutex_lock(&callback_mutex);
	registered_callback[protocol] = callback;
	pthread_mutex_unlock(&callback_mutex);
	return 0;
}

/**
* @return 0 on success, -1 on error.
*/
int init_mutex(void) {
	pthread_mutex_init(&sendpacket_mutex, NULL);
	pthread_mutex_init(&callback_mutex, NULL);
	return 0;
}

/**
* @brief Start capture a device.
*
* @param id the id of the device.
* @return 0 on success, -1 on error.
*/
int start_capture(int id) {
	int ret;
	struct pcap_pkthdr* hdr;
	unsigned char* data;
	while (1) {
		ret = pcap_next_ex(add_handles[id], &hdr, 
			(const unsigned char **)&data);
		if (ret < 0) {
			printf("pcap_next_ex error\n");
			return -1;
		}
		struct ethhdr* e_hdr = (struct ethhdr*)data;
		//device should not receive this packet
		int proto = htons(e_hdr->h_proto);
		if (compare_mac_addr(e_hdr->h_dest, add_dev_mac[id])) {
			if (!is_broadcast_mac(e_hdr->h_dest)) {
				continue;
			}
		}
		if (registered_callback!=NULL) {//if callback has benn set
			pthread_mutex_lock(&callback_mutex);
			if (registered_callback[proto](data, hdr->caplen, id) < 0) {
				printf("Callback error %s\n", add_devs[id]->name);
				pthread_mutex_unlock(&callback_mutex);
				exit(0);
			}
			pthread_mutex_unlock(&callback_mutex);
		}
	}
	return 0;
}

void* start_capture_pthread(void* arg) {
	start_capture((int)(long)(arg));
}


//newly add for lab2 arp protocol
int sendBoardcastFrame(const void* buf, int len, int ethtype, int id) {
	if (len > 1500) {//ETH_DATA_LEN
		fprintf(stderr, "too large for a ethernetII packet\n");
		return -1;
	}
	int		total_len;
	struct ethhdr* hdr;
	void* payload_p, * tail_p;
	char* packet_buf;
	total_len = len + sizeof(struct ethhdr) + 4;
	packet_buf = (char*)malloc(total_len);
	hdr = (struct ethhdr*)packet_buf;
	payload_p = (void*)(packet_buf + sizeof(struct ethhdr));
	tail_p = (void*)(packet_buf + sizeof(struct ethhdr) + len);

	//memcpy(&hdr->h_dest, destmac, ETH_ALEN);
	memset(&hdr->h_dest, 0xff, ETH_ALEN);
	/*
	if (get_mac_addr(add_devs[id], (void*)&hdr->h_source) < 0) {
		fprintf(stderr, "cannot get src mac address\n");
		return -1;
	}*/
	memcpy(&hdr->h_source, add_dev_mac[id], ETH_ALEN);
	hdr->h_proto = htons(ethtype);
	memcpy(payload_p, buf, len);
	memset(tail_p, 0, 4);

	pthread_mutex_lock(&sendpacket_mutex);
	if (pcap_sendpacket(add_handles[id], packet_buf, total_len) < 0) {
		pthread_mutex_unlock(&sendpacket_mutex);
		fprintf(stderr, "Error with pcap_sendpacket\n");
		return -1;
	}
	//printf("send...\n");
	pthread_mutex_unlock(&sendpacket_mutex);
	return 0;
}