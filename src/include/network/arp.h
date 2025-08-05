/*
* arp.h
* header file to support arp protocol
*/
#include<netinet/ether.h>
#include<netinet/ip.h>

#define ARP_MAX_TIMEOUT_MS 6000
#define ARP_MAX_RECORD_NUM 128
#define SEC_TO_NSEC 1000000000 //1e9
#define SEC_TO_MSEC 1000000	   //1e6

/*
* struct of an arp request/reply datagram
* 由于lab只考虑ipv4&&ethernet2，某些字段已经确定，不可更改
* 默认arp报文是固定长度的。
*/
struct arp_datagram {
	unsigned short hardware;		//ethernet
	unsigned short protocol;		//IPv4
	unsigned char h_size;			//hardware size
	unsigned char p_size ;			//protocol size
	unsigned short opcode;			//request==1,reply==2
	unsigned char src_mac_addr[6];
	unsigned char src_ip_addr[4];
	unsigned char dst_mac_addr[6];		//should be 0::0, if it is a request
	unsigned char dst_ip_addr[4];
};

/*
* this struct records mapping relationship between ip and mac
* and arp record should get oldder
*/
struct arp_record {
	unsigned long long timestamp;
	unsigned int ip_addr;	//注意这里的大小端, 
	//只要不涉及到datagram发送，就用int存储，且大小端顺序和char[4]保持一致
	unsigned char mac_addr[6];
};


/*
* used for aging algorithm
*/
unsigned long long get_time_ms();
/*
* for ip-arp mapping
* 注意老化！
* return NULL if failed
*/
struct arp_record* find_arp_record(unsigned int ip);

/*
* if arp record table is full
* find the oldest one
* default -- find the first one
*/
struct arp_record* find_evict_arp_record();

/*
* send arp reply
* return 0 on success, -1 if error
* id----device id
*/
int send_arp_reply(const void* dst_mac_addr, const void* dst_ip_addr, int id);

/*
* send arp request(boardcast)
* this datagram should be sent by
* sendBoardcastFrame
*/
int send_arp_boardcast(const void* dst_ip_addr, int id);

/*
* arp frame handler
* generate a new record, find an empty slot or an evict 
* recoed and put this new record into arp record table
*/
int arp_frame_handler(const void* buf, int len, int id);

/*
* set an arp routine
*/
void arp_routine();
void* arp_routine_pthread(void *arg);
int arp_init();