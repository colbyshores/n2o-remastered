/* The network on Linux: ENet's own unix.c makes the sockets, so only the address is left to find. */
#include "n2o/platform.h"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <string.h>

bool plat_net_start(void) { return true; }
void plat_net_stop(void) {}

/* The first interface that is up and is not the loopback. Only looks; sends nothing. */
bool plat_net_address(uint8_t ip[4])
{
    struct ifaddrs* all;
    bool found = false;
    if (getifaddrs(&all))
        return false;
    for (const struct ifaddrs* i = all; i && !found; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK))
            continue;
        memcpy(ip, &((const struct sockaddr_in*)(const void*)i->ifa_addr)->sin_addr.s_addr, 4);
        found = true;
    }
    freeifaddrs(all);
    return found;
}
