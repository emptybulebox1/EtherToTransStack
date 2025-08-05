/*
* routing.h
* support routing in network layer
* mainly use RIPv2 protocol
* but it does not encapsuled in a udp packet, 
* (just sent by ethernet2  frame)
*/

#include <unistd.h>
#include <network/device.h>

#define ETH_P_MYRIP			0x518 //defined by myself
#define MAX_ROUTING_RECORD  MAX_DEVICES
#define ROUNTING_DIST_INF	0x10 //16, just like rip protocol


/*
* routing_entry
* used for both routing table & rip datagram
*/
struct routing_entry {
	unsigned int ip_addr;
	unsigned int ip_mask;
	unsigned char mac_addr[6];
	unsigned short dist;
	int device_id;
};

struct routing_hdr {
	unsigned char src_mac_addr[6];
	unsigned char dst_mac_addr[6];
	unsigned short opcode; //1--request, 2--response
	unsigned request_id; //small is means it's the eraly routing_datagram
	int routing_entry_cnt; //leave 0 if it's a request
};

struct routing_record {
	struct routing_hdr header;
	struct routing_entry* entry_list;
};

/*
* init routing entry --static
* put all devices in this ns to routing_entry
*/
int init_routing_entry();
/*
* user_add_routing_entry
* manully add a routing entry to routing table
* only to support setRoutingTable
*/
int user_add_routing_entry(unsigned int ip_addr, unsigned int ip_mask, 
	const void* nextHopMAC, int device_id);
/*
* send route request
* implete just like arp_request
*/
int send_route_request(int device_id);
/*
* update routing table
* check all routing records and find the shortest path by floyd algorithm
*/
void update_routing_table();
/*
* route_frame_handler
* remember to judge if it is a request or a response
*/
int routing_frame_handler(const void* buf, int len, int id);
/*
* routing routine
* rememer to finish a read - write lock
*/
void routing_routine();
void *routing_routine_pthread(void * argv);
int routing_init();

/*
* other helper functions
*/
void print_routing_frame(const void* buf, int len);
void print_routing_table();
int routing_query(unsigned int ip_addr, void* dst_mac_addr, int* dev_id);