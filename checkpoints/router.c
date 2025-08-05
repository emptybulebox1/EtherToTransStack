#include <link/packetio.h>
#include <link/util.h>
#include <network/arp.h>
#include <network/device.h>
#include <network/util.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>

#include <network/routing.h>
#include <network/ip.h>

int device_id[MAX_DEVICES];
int num;

int IPCallback(const void* buf, int len) {
	struct iphdr* i_hdr = (struct iphdr*)buf;
	void* i_payload = (void*)buf + (i_hdr->ihl << 2);
	printf("IPCallback in router, src's IP:");
	print_ip_addr(&i_hdr->saddr);
	printf("dst's IP:");
	print_ip_addr(&i_hdr->daddr);
	printf("ttl:%d, payload is:\n%s", i_hdr->ttl, (const char*)i_payload);
	return 0;
}

int main() {
	initDevice();
	for (pcap_if_t* p = initdevs; p; p = p->next) {
		if (strncmp("veth", p->name, 4) == 0) {
			//add all veth
			device_id[num] = addDevice(p->name);
			getDeviceIPAddress(num);
			printf("device ID %d, MAC-IP:", num);
			print_mac_address(add_dev_mac[num]);
			print_ip_addr(&add_device_ipaddr[num]);
			num++;
		}
	}
	arp_init();
	routing_init();
	IP_init();
	setIPPacketReceiveCallback(IPCallback);
	while (1) {
		sleep(10);
	}
	return 0;
}