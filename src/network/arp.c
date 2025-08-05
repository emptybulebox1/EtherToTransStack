/*
* arp.h
* header file to support arp protocol
*/

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

#include <network/arp.h>
#include <link/util.h>
#include <network/util.h>
#include <network/device.h>
#include <link/packetio.h>

struct arp_record arp_table[ARP_MAX_RECORD_NUM];
pthread_t arp_thread;

unsigned long long get_time_ms() {
	//remember to round down
	struct timespec tm;
	timespec_get(&tm, TIME_UTC);
	return (tm.tv_nsec + ((unsigned long long)tm.tv_sec * SEC_TO_NSEC))
		/ SEC_TO_MSEC;
}

struct arp_record* find_arp_record(unsigned int ip) {
	//each arp_table's bit is intially zero
	//which means a whole new arp_record is always
	//the oldest one that should always to be selected
	unsigned long long cur_time = get_time_ms();
	for (int i = 0; i < ARP_MAX_RECORD_NUM; ++i) {
		if (ip == arp_table[i].ip_addr &&
			cur_time < arp_table[i].timestamp + ARP_MAX_TIMEOUT_MS) {
			return &arp_table[i];
		}
	}
	return NULL;
}

struct arp_record* find_evict_arp_record() {
	int ret = 0;
	for (int i = 0; i < ARP_MAX_RECORD_NUM; ++i) {
		//find the oldest one
		if (arp_table[i].timestamp < arp_table[ret].timestamp)
			ret = i;
	}
	return &arp_table[ret];
}

int send_arp_reply(const void* dst_mac_addr, const void* dst_ip_addr, int id) {
	struct arp_datagram* data = malloc(sizeof(struct arp_datagram));
	//network is bit endian, so we dont need to worry about overflow
	data->hardware = htons(0x001);  data->protocol = htons(0x800);
	data->h_size = htons(0x006);		data->p_size = htons(0x004);
	data->opcode = htons(0x002); //this is a reply

	memcpy(data->src_mac_addr, add_dev_mac[id], 6);
	memcpy(data->src_ip_addr, &add_device_ipaddr[id], 4);
	memcpy(data->dst_mac_addr, dst_mac_addr, 6);
	memcpy(data->dst_ip_addr, dst_ip_addr, 4);

	if (sendFrame((const void*)data, sizeof(struct arp_datagram), ETH_P_ARP, dst_mac_addr, id) < 0) {
		fprintf(stderr, "error at sendFrame in send_arp_reply\n");
		free(data);//remember to free something
		return -1;
	}
	free(data);
	return 0;
}

int send_arp_boardcast(const void* dst_ip_addr, int id) {
	struct arp_datagram* data = malloc(sizeof(struct arp_datagram));
	//network is bit endian, so we dont need to worry about overflow
	data->hardware = htons(0x001);  data->protocol = htons(0x800);
	data->h_size = htons(0x006);		data->p_size = htons(0x004);
	data->opcode = htons(0x001); //this is a request

	memcpy(data->src_mac_addr, add_dev_mac[id], 6);
	memcpy(data->src_ip_addr, &add_device_ipaddr[id], 4);
	memset(data->dst_mac_addr, 0, 6); //in a boardcast, we set dstmac all zero
	memcpy(data->dst_ip_addr, dst_ip_addr, 4);

	if (sendBoardcastFrame((const void*)data, sizeof(struct arp_datagram), ETH_P_ARP, id) < 0) {
		fprintf(stderr, "error at sendBoardFrame in send_arp_reply\n");
		free(data);//remember to free something
		return -1;
	}
	free(data);
	return 0;
}

/*
* we do NOT need to support gratious arp at lab2?
* -----because we build the whole network and can manage
*	each ns' IP addr without duplicate
*/
int arp_frame_handler(const void* buf, int len, int id) {
	//the frame we received is always a ethernet2 frame
	//which means there are some bits ahead of arp_datagram that we should skip
	const struct arp_datagram* p = (struct arp_datagram*)(buf + sizeof(struct ethhdr));
	struct arp_record* r = find_arp_record(*((unsigned int *)p->src_ip_addr));

	//printf("arp_frame_handler,	 src MAC-IP:\n");
	//print_mac_address(p->src_mac_addr);
	//print_ip_addr(p->src_ip_addr);

	if (r != NULL) {
		memcpy(r->mac_addr, p->src_mac_addr, 6);
	}
	else {
		r = find_evict_arp_record();
		memcpy(r->mac_addr, p->src_mac_addr, 6);
		memcpy(&r->ip_addr, p->dst_ip_addr, 4);
	}
	//update time stamp
	r->timestamp = get_time_ms();

	return 0;
}

void arp_routine() {
	while (1) {
	//sleep time should less than ARP_MAX_TIMEOUT_MS
		sleep(5);
		for (int i = 0; i < add_dev_cnt; ++i) {
			send_arp_boardcast(&add_device_ipaddr[i], i);
		}
	}
}

void* arp_routine_pthread(void* arg) {
	arp_routine();
	return NULL;
}

int arp_init() {
	setFrameReceiveCallback(arp_frame_handler, ETH_P_ARP);//here we got some problems
	pthread_create(&arp_thread, NULL, &arp_routine_pthread, NULL);
	return 0;
}