/**
* @file packetio.h
* @brief Library supporting parsing Ethernet II frames.
*/
#include <pcap/pcap.h>
#include <netinet/ether.h>

/**
* @brief Get MAC address of a device.
*
* @param device Pointer to the device.
* @param result The address to save the parse result.
* @return 0 on success, -1 on error.
*/
int get_mac_addr(pcap_if_t* device, void* result);

/**
* @brief Get source address of an Ethernet II frame.
*
* @param frame Pointer to the frame.
* @param result The address to save the parse result.
* @return 0 on success, -1 on error.
*/
void get_src_addr(const void* frame, void* result);

/**
* @brief Get source address of an Ethernet II frame.
*
* @param frame Pointer to the frame.
* @param result The address to save the parse result.
* @return 0 on success, -1 on error.
*/
void get_dst_addr(const void* frame, void* result);

/**
* @brief Get payload of an Ethernet II frame.
*
* @param frame Pointer to the frame.
* @param len length of the frame.
* @param result The address to save the parse result.
* @return length of payload on success, -1 on error.
*/
void get_payload(const void* frame, int len, void* result);

/**
* @brief Print MAC address
*
* @param addr Pointer to the MAC address.
* @return 0 on success, -1 on error.
*/
void print_mac_address(const void* addr);

/**
* @brief compare mac address
* @param addr1 addr2 (char[6])
* return 0 if addr1==addr2 else return 1
*/
int compare_mac_addr(const void* addr1, const void* addr2);

/**
* @brief compare with 0xff0xff...
* return 1 if addr is a broadcast address
*/
int is_broadcast_mac(const void* addr);