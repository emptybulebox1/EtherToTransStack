/**
* @file ip.c
* @brief Library supporting sending / receiving IP packets encapsulated
* in an Ethernet II frame .
*/
#include <network/routing.h>
#include <network/arp.h>
#include <network/util.h>
#include <link/util.h>
#include <link/device.h>
#include <network/ip.h>

#include <pthread.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

// this acts like a timestamp
unsigned short cur_packet_id;
// callback function 'only' for the host to decide how to deal with received ip packet
IPPacketReceiveCallback ip_callback;
pthread_mutex_t ip_callback_mutex, cur_packet_id_mutex;
const unsigned char broadcast[6] = {
		0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};

int IPEthCallback(const void* buf, int len, int id);

void IP_init() {
	ip_callback = NULL;//set in setIPPacketReceiveCallback
	pthread_mutex_init(&ip_callback_mutex, NULL);
	pthread_mutex_init(&cur_packet_id_mutex, NULL);
	setFrameReceiveCallback(IPEthCallback, ETH_P_IP);//Im not sure if gcc can find this macro...
}

int IPEthCallback(const void* buf, int len, int id) {
	const struct ethhdr* e_hdr = buf;
	const struct iphdr* i_hdr = buf + sizeof(struct ethhdr);
	int local_dev = -1;
	//find which local device should receive this packet
	for (int i = 0; i < add_dev_cnt; ++i) {
		if (i_hdr->daddr == add_device_ipaddr[i]) {
			local_dev = i;
			break;
		}
	}
	if (local_dev != -1) {
		//I'm a host(receiver) and I should process this ip datagram
		pthread_mutex_lock(&ip_callback_mutex);
		int r = 0;
		if (ip_callback == NULL) {//havent set yet...
			pthread_mutex_unlock(&ip_callback_mutex);
			return 0;
		}
		else {
			r = ip_callback((void*)i_hdr, htons(i_hdr->tot_len));
		}
		pthread_mutex_unlock(&ip_callback_mutex);
		return r;
	}
	
	//if (!compare_mac_addr(broadcast, e_hdr->h_dest)) {//receive a broadcast frame
	if (is_broadcast_mac(e_hdr->h_dest)) {
		return 0;// just ignore it
	}
	//no! you should call IPforwarding
	//return forwardPacket((const void*)i_hdr, htons(i_hdr->tot_len));
	struct iphdr* tmp = (struct iphdr*)i_hdr;
	tmp->ttl--;
	if (i_hdr->ttl == 0) {
		printf("this packet' ttl is 0\n");
		return -1;//I'm not sure if it is suitable...
	}
	return forwardPacket((const void*)i_hdr, htons(i_hdr->tot_len));
}


int sendIPPacket(const struct in_addr src, const struct in_addr dest,
	int proto, const void* buf, int len)
{
	void* sbuf = malloc(len + sizeof(struct iphdr));
	struct iphdr* i_hdr = sbuf;
	//void* payload = sbuf + sizeof(struct iphdr);
	//there is no need to ues htons if the length of the field is 8 or 4
	i_hdr->ihl = 5;//assume that there's no option field
	i_hdr->version = 4;//ipv4
	i_hdr->tos = 0;//normal service
	i_hdr->tot_len = htons(len + sizeof(struct iphdr));
	//we need a lock here
	pthread_mutex_lock(&cur_packet_id_mutex);
	cur_packet_id++;
	i_hdr->id = htons(cur_packet_id);
	pthread_mutex_unlock(&cur_packet_id_mutex);
	i_hdr->frag_off = 0;//no fragment (not implemented yet...)
	i_hdr->ttl = 64;
	i_hdr->protocol = proto;
	//we skip checksum, and fill it in function forwardPacket
	i_hdr->saddr = src.s_addr; i_hdr->daddr = dest.s_addr;

	void* payload = sbuf + (((size_t)i_hdr->ihl) << 2);
	memcpy(payload, buf, len);
	if (forwardPacket(sbuf, len + sizeof(struct iphdr)) < 0) {
		printf("forwardPacket failed in sendIPPacket\n");
		free(sbuf);
		return -1;
	}
	free(sbuf);
	return 0;
}

int setIPPacketReceiveCallback(IPPacketReceiveCallback callback) {
	pthread_mutex_lock(&ip_callback_mutex);
	ip_callback = callback;
	pthread_mutex_unlock(&ip_callback_mutex);
	return 0;
}

int setRoutingTable(const struct in_addr dest,
	const struct in_addr mask,
	const void* nextHopMAC, const char* device)
{
	int device_id = -1;
	for (int i = 0; i < add_dev_cnt; i++) {
		if (strcmp(device, add_devs[i]->name) == 0) {
			device_id = i;
			break;
		}
	}
	if (device_id == -1) {
		printf("cannot find device %s.\n", device);
		return -1;
	}
	if (user_add_routing_entry(dest.s_addr, mask.s_addr, nextHopMAC, device_id) < 0) {
		printf("user_add_routing_entry() in setRoutingTable() failed\n");
		return -1;
	}
	return 0;
}

int forwardPacket(const void* send_buf, int len) {
	struct iphdr* i_hdr = (struct iphdr*)send_buf;
	unsigned char nextHopMAC[6];
	int dev_id;
	if (routing_query(i_hdr->daddr, nextHopMAC, &dev_id) < 0) {
		printf("routing_query error in forwardPacket\n");
		return -1;
	}
	i_hdr->check = get_checksum((unsigned short*)i_hdr, (i_hdr->ihl << 2));
	//in what situation will this happen?
	//if (!compare_mac_addr(nextHopMAC, broadcast)) {
	if (is_broadcast_mac(nextHopMAC)) {
		//only when distance is 0
		struct arp_record* ar = find_arp_record(i_hdr->daddr);
		if (ar == NULL) {//send an arp broadcast
			if (send_arp_boardcast(&(i_hdr->daddr), dev_id) < 0) {
				printf("send_arp_boardcast failed in forwardPacket\n");
				return -1;
			}
		}
		else {
			memcpy(nextHopMAC, ar->mac_addr, 6);
		}
	}
	if (sendFrame(send_buf, len, ETH_P_IP, nextHopMAC, dev_id) < 0) {
		printf("sendFrame failed in forwardPacket, cannot send this eth frame\n");
		return -1;
	}
	//debug info...
	return 0;
}
