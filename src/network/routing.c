/*
* routing.h
* support routing in network layer
* mainly use RIPv2 protocol
* but it does not encapsuled in a udp packet, 
* (just sent by ethernet2  frame)
*/
#include <network/routing.h>
#include <network/arp.h>
#include <network/util.h>
#include <link/util.h>
#include <link/device.h>


#include <pthread.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

struct routing_entry user_add_entries[MAX_ROUTING_RECORD];
int user_add_entries_cnt;
pthread_mutex_t user_add_entries_mutex;

struct routing_entry* routing_table;
int routing_table_cnt;
pthread_mutex_t routing_table_mutex;

struct routing_record routing_record[MAX_ROUTING_RECORD];
int routing_record_cnt;
pthread_mutex_t routing_record_mutex;

int routing_request_id;// a time stamp
pthread_t routing_thread;
pthread_mutex_t reader_mutex;
int reader_cnt;

int init_routing_entry() {
	user_add_entries_cnt = 0;
	routing_table_cnt = add_dev_cnt;
	routing_table = malloc(routing_table_cnt * sizeof(struct routing_entry));
	for (int i = 0; i < routing_table_cnt; ++i) {
		routing_table[i].device_id = i;
		routing_table[i].dist = 0;
		routing_table[i].ip_addr = add_device_ipaddr[i] & add_device_ipmask[i];
		routing_table[i].ip_mask = add_device_ipmask[i];
		memset(routing_table[i].mac_addr, 0xff, 6);
	}
	
	return 0;
}

int user_add_routing_entry(unsigned int ip_addr, unsigned int ip_mask,
	const void* nextHopMAC, int device_id) {
	//remember mutex_lock
	pthread_mutex_lock(&user_add_entries_mutex);
	if (user_add_entries_cnt >= MAX_ROUTING_RECORD) {
		fprintf(stderr, "user_add_entries full\n");
		pthread_mutex_unlock(&user_add_entries_mutex);
		return - 1;
	}
	user_add_entries[user_add_entries_cnt].device_id = device_id;
	user_add_entries[user_add_entries_cnt].dist = 0;
	user_add_entries[user_add_entries_cnt].ip_addr = ip_addr;
	user_add_entries[user_add_entries_cnt].ip_mask = ip_mask;
	memcpy(user_add_entries[user_add_entries_cnt].mac_addr, nextHopMAC, 6);
	user_add_entries_cnt++;
	pthread_mutex_unlock(&user_add_entries_mutex);
	return 0;
}

int send_route_request(int device_id) {
	struct routing_hdr* pkt = malloc(sizeof(struct routing_hdr));
	pkt->opcode = htons(0x001);
	memset(pkt->dst_mac_addr, 0xff, 6);//broadcast frame
	pkt->request_id = routing_request_id;
	pkt->routing_entry_cnt = 0;
	memcpy(pkt->src_mac_addr, add_dev_mac[device_id], 6);
	if (sendBoardcastFrame((const void*)pkt, sizeof(struct routing_hdr), ETH_P_MYRIP, device_id) < 0) {
		free(pkt);
		//fprintf(stderr, "send_route_request failed\n");
		return -1;
	}
	free(pkt);
	return 0;
}

void update_routing_table() {
	//add all local devices in a temporaty list
	pthread_mutex_lock(&routing_record_mutex);
	pthread_mutex_lock(&user_add_entries_mutex);
	int up_boundary = 0;
	struct routing_entry* tmp_list;
	up_boundary += add_dev_cnt;
	up_boundary += user_add_entries_cnt;
	for (int i = 0; i < routing_record_cnt; ++i) {
		up_boundary += routing_record[i].header.routing_entry_cnt;
	}
	//we do not need such a big list actually
	tmp_list = (struct routing_entry*)malloc(sizeof(struct routing_entry) * up_boundary);
	//try to replace tihs loop
	//memcpy(tmp_list, routing_table, sizeof(struct routing_entry) * add_dev_cnt);
	for (int i = 0; i < add_dev_cnt; ++i) {
		//the same as init routing
		tmp_list[i].device_id = i;
		memset(tmp_list[i].mac_addr, 0xff, 6);
		tmp_list[i].ip_addr = add_device_ipaddr[i] & add_device_ipmask[i];
		tmp_list[i].ip_mask = add_device_ipmask[i];
		tmp_list[i].dist = 0;
	}
	for (int i = 0; i < user_add_entries_cnt; ++i) {
		int p = i + add_dev_cnt;
		tmp_list[p].device_id = user_add_entries[i].device_id;
		memset(tmp_list[p].mac_addr, 0xff, 6);
		tmp_list[p].ip_addr = user_add_entries[i].ip_addr;
		tmp_list[p].ip_mask = user_add_entries[i].ip_mask;
		tmp_list[p].dist = 0;
	}
	int tmp_cnt = add_dev_cnt + user_add_entries_cnt;
	pthread_mutex_unlock(&user_add_entries_mutex);



	//run shrotest path algorithm
	for (int i = 0; i < routing_record_cnt; ++i) {
		//routing record entry pointer rrpt
		struct routing_entry* rrpt = routing_record[i].entry_list;
		int local_dev = -1;
		//find which local device is the dst of this rr
		for (int id = 0; id < add_dev_cnt; ++id) {
			if (compare_mac_addr(add_dev_mac[id], routing_record[i].header.dst_mac_addr) == 0) {
				local_dev = id;
				break;
			}
		}//cannot find which device the rr wants to send, just skip it
		if (local_dev == -1)  continue;
		
		//foreach routing entry
		for (int j = 0; j < routing_record[i].header.routing_entry_cnt; ++j) {
			if (compare_mac_addr(rrpt[j].mac_addr, routing_record[i].header.dst_mac_addr) == 0)
				continue; //a meaningless entry
			
			if (rrpt[j].dist >= ROUNTING_DIST_INF - 1) 
				continue; //infinitive distance
			
			int new_node = 1;
			//for each entry in tmp list, 
			//compare current distance and the distance between rrpt[j]<-rr[i].src_mac<-local node
			for (int k = 0; k < tmp_cnt; ++k) {
				if ((rrpt[j].ip_addr != tmp_list[k].ip_addr) || (rrpt[j].ip_mask != tmp_list[k].ip_mask)) 
					continue; 
				new_node = 0;
				if (rrpt[j].dist + 1 >= tmp_list[k].dist) 
					continue;//not the shortest path
				tmp_list[k].dist = rrpt[j].dist + 1;
				tmp_list[k].device_id = local_dev;
				//find which interface should forward a packet with dst tmp_list[k].mac_addr
				memcpy(tmp_list[k].mac_addr, routing_record[i].header.src_mac_addr, 6);
			}
			// if we find a new network interface
			if (new_node==1) {
				tmp_list[tmp_cnt].ip_addr = rrpt[j].ip_addr;
				tmp_list[tmp_cnt].ip_mask = rrpt[j].ip_mask;
				tmp_list[tmp_cnt].dist = rrpt[j].dist + 1;
				tmp_list[tmp_cnt].device_id = local_dev;
				memcpy(tmp_list[tmp_cnt].mac_addr,
					routing_record[i].header.src_mac_addr, 6);
				tmp_cnt++;
			}
		}
	}

	//update routing table
	pthread_mutex_lock(&routing_table_mutex);
	routing_table_cnt = tmp_cnt;
	free(routing_table);
	routing_table = malloc(sizeof(struct routing_entry) * tmp_cnt);
	memcpy(routing_table, tmp_list, sizeof(struct routing_entry) * tmp_cnt);
	pthread_mutex_unlock(&routing_table_mutex);

	//free cur_entries & routing reocrd & free rr lock
	for (int i = 0; i < routing_record_cnt; ++i) {
		free(routing_record[i].entry_list);
	}
	routing_record_cnt = 0;
	free(tmp_list);
	pthread_mutex_unlock(&routing_record_mutex);
}

int routing_frame_handler(const void* buf, int len, int id) {
	const struct ethhdr* e_hdr = buf;
	const struct routing_hdr* pkt_hdr = buf + sizeof(struct ethhdr);
	//printf("received a routing frame from device %d\n", id);
	//print_routing_frame(pkt_hdr, len);
	
	if (pkt_hdr->opcode == htons(0x0001)) {
		//read from routing table(read lock)
		pthread_mutex_lock(&routing_table_mutex);

		size_t bufsz = 
			sizeof(struct routing_hdr) + sizeof(struct routing_entry) * routing_table_cnt;
		unsigned char * send_pkt = malloc(bufsz);
		struct routing_hdr* buf_hdr = 
			(struct routing_hdr*)send_pkt;
		struct routing_entry* entry_ptr = 
			(struct routing_entry*)(send_pkt + sizeof(struct routing_hdr));
		buf_hdr->opcode = htons(0x0002);
		//not routing_request_id!!!
		buf_hdr->request_id = pkt_hdr->request_id;
		memcpy(buf_hdr->src_mac_addr, add_dev_mac[id], 6);
		memcpy(buf_hdr->dst_mac_addr, e_hdr->h_source, 6);
		buf_hdr->routing_entry_cnt = routing_table_cnt;
		memcpy((void*)entry_ptr, routing_table, sizeof(struct routing_entry) * routing_table_cnt);

		pthread_mutex_unlock(&routing_table_mutex);

		if (sendFrame(send_pkt, bufsz, ETH_P_MYRIP, e_hdr->h_source, id) < 0) {
			//fprintf(stderr, "unable to send rip_reply packet\n");
			free(send_pkt);
			return -1;
		}
		free(send_pkt);
		return 0;
	}
	else if (pkt_hdr->opcode == htons(0x0002)) {
		if (pkt_hdr->request_id != routing_request_id) {
			//printf("received an outdated routing response\n");
			return 0;
		}
		//add this new routing 
		pthread_mutex_lock(&routing_record_mutex);
		memcpy(&routing_record[routing_record_cnt].header, pkt_hdr, sizeof(struct routing_hdr));
		routing_record[routing_record_cnt].entry_list = 
			malloc(pkt_hdr->routing_entry_cnt * sizeof(struct routing_entry));
		const void* p = buf + sizeof(struct ethhdr) + sizeof(struct routing_hdr);
		int sz = sizeof(struct routing_entry) * pkt_hdr->routing_entry_cnt;
		memcpy(routing_record[routing_record_cnt].entry_list, p, sz);
		//avoid record_cnt overflow
		routing_record_cnt = (routing_record_cnt + 1) % MAX_ROUTING_RECORD;
		pthread_mutex_unlock(&routing_record_mutex);
	}
	else {
		//fprintf(stderr, "unknown routing frame\n");
		//this is not serious enough to return -1
	}
	return 0;
}

void routing_routine() {
	while (1) {
		sleep(1);
		for (int i = 0; i < add_dev_cnt; ++i) {
			send_route_request(i);
		}
		sleep(15);
		update_routing_table();
		//print_routing_table();
		routing_request_id++;
	}
}

void* routing_routine_pthread(void* argv) {
	routing_routine();
	return NULL;
}

int routing_init() {
	init_routing_entry();
	pthread_mutex_init(&user_add_entries_mutex, NULL);
	pthread_mutex_init(&routing_table_mutex, NULL);
	pthread_mutex_init(&routing_record_mutex, NULL);
	pthread_mutex_init(&reader_mutex, NULL);
	reader_cnt = 0;
	routing_record_cnt = 0;
	setFrameReceiveCallback(routing_frame_handler, ETH_P_MYRIP);
	pthread_create(&routing_thread, NULL, &routing_routine_pthread, NULL);
	return 0;
}

void print_routing_frame(const void* buf, int len) {
	if (len < 0) {
		fprintf(stderr, "bad frame\n");
	}
	const struct routing_hdr* hdr = buf;
	printf("src mac:");
	print_mac_address(hdr->src_mac_addr);
	printf("dst mac:");
	print_mac_address(hdr->dst_mac_addr);
	printf("opcode:%d, request id:%d, routing entries: %d\n", 
		htons(hdr->opcode), hdr->request_id, hdr->routing_entry_cnt);
}

void print_routing_table() {
	//reader lock
	pthread_mutex_lock(&reader_mutex);
	if (reader_cnt == 0) {
		pthread_mutex_lock(&routing_table_mutex);
	}
	reader_cnt++;
	pthread_mutex_unlock(&reader_mutex);

	//reading section
	pthread_mutex_lock(&reader_mutex);// I hope to completely print a table at a time
	printf("print routing table:    ");
	printf("table length: %d\n", routing_table_cnt);
	for (int i = 0; i < routing_table_cnt; ++i) {
		printf("entry %d: \n", i);
		printf("ip_addr:"); print_ip_addr(&routing_table[i].ip_addr);
		printf("ip_mask:"); print_ip_addr(&routing_table[i].ip_mask);
		printf("dst mac:"); print_mac_address(&routing_table[i].mac_addr);
		printf("device: %d", routing_table[i].device_id);
		printf("distance:%d\n", routing_table[i].dist);
	}
	pthread_mutex_unlock(&reader_mutex);

	pthread_mutex_lock(&reader_mutex);
	if (reader_cnt == 1) {
		pthread_mutex_unlock(&routing_table_mutex);
	}
	reader_cnt--;
	pthread_mutex_unlock(&reader_mutex);
}

int routing_query(unsigned int ip_addr, void* dst_mac_addr, int* dev_id) {
	//give an ip_addr, return dst_mac_addr which is the next jump
	//including mac & devid
	unsigned int l_mask = 0;//longest prifix
	int e_id = -1;//entry's id (routing table)
	//printf("current table is:\n");
	//print_routing_table();
	//printf("in function routing_query we query\n");
	//print_ip_addr(&ip_addr);
	//reader lock
	pthread_mutex_lock(&reader_mutex);
	if (reader_cnt == 0) {
		pthread_mutex_lock(&routing_table_mutex);
	}
	reader_cnt++;
	pthread_mutex_unlock(&reader_mutex);

	//read section
	for (int i = 0; i < routing_table_cnt; ++i) {
		unsigned int ip_group = ip_addr & routing_table[i].ip_mask;
		if (ip_group == routing_table[i].ip_addr) {
			if (e_id == -1 || routing_table[i].ip_mask > l_mask) {
				l_mask = routing_table[i].ip_mask;
				e_id = i;
			}
		}
	}

	if (e_id != -1) {
		memcpy(dst_mac_addr, routing_table[e_id].mac_addr, 6);
		*dev_id = routing_table[e_id].device_id;
	}//cannot immediately return if e_id == -1

	pthread_mutex_lock(&reader_mutex);
	if (reader_cnt == 1) {
		pthread_mutex_unlock(&routing_table_mutex);
	}
	reader_cnt--;
	pthread_mutex_unlock(&reader_mutex);
	
	if (e_id == -1) {
		return -1;
	}
	return 0;
}