/* The network on the 3DS: the socket service, lent a megabyte while a network page or game is open, and ENet's socket
 * calls on it (enet.h lists them; on Linux ENet's own unix.c has them). The service differs from Linux in three ways that
 * matter here: it has no sendmsg and recvmsg, it knows no broadcast option and simply sends such datagrams, and every call
 * is a message to another process. All of it runs in the game's thread on core 0 and nothing waits.
 *
 * UNTESTED ON A CONSOLE. That includes whether a broadcast arrives anywhere (SPEC.md 8.3). */
#include "n2o/platform.h"

#include <3ds.h>
#include <arpa/inet.h>
#include <enet/enet.h>
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#define SOC_ALIGN 0x1000u
#define SOC_SIZE 0x100000u              /* ENet asks for 256 KB each way, and there are two sockets at most */

/* ---- the service ---- */

static u32* soc_memory;

bool plat_net_start(void)
{
    if (soc_memory)
        return true;
    plat_update_do(N2O_UPDATE_DROP);    /* it has the socket service, of which there is one */
    u32 wifi = 0;
    acInit();                           /* 0: no access point, so the answer is known without waiting for one */
    const bool connected = R_SUCCEEDED(ACU_GetWifiStatus(&wifi)) && wifi;
    acExit();
    if (!connected) {
        plat_log("net: Wi-Fi is not connected");
        return false;
    }
    soc_memory = memalign(SOC_ALIGN, SOC_SIZE);
    if (!soc_memory) {
        plat_log("net: no memory for the socket service");
        return false;
    }
    const Result r = socInit(soc_memory, SOC_SIZE);
    if (R_FAILED(r)) {
        plat_log("net: the socket service did not start (%08lx)", (unsigned long)r);
        free(soc_memory);
        soc_memory = NULL;
        return false;
    }
    plat_log("net: socket service started");
    return true;
}

void plat_net_stop(void)
{
    if (!soc_memory)
        return;
    socExit();                          /* the memory is the service's until this returns */
    free(soc_memory);
    soc_memory = NULL;
    plat_log("net: socket service stopped");
}

bool plat_net_address(uint8_t ip[4])
{
    const u32 own = soc_memory ? (u32)gethostid() : 0;      /* in network order */
    memcpy(ip, &own, 4);
    return own != 0 && own != 0xFFFFFFFFu;
}

/* ---- ENet's clock ---- */

static enet_uint32 clock_base;

static enet_uint32 clock_ms(void) { return (enet_uint32)osGetTime(); }
int enet_initialize(void) { return 0; }
void enet_deinitialize(void) {}
enet_uint32 enet_host_random_seed(void) { return (enet_uint32)svcGetSystemTick(); }
enet_uint32 enet_time_get(void) { return clock_ms() - clock_base; }
void enet_time_set(enet_uint32 now) { clock_base = clock_ms() - now; }

/* ---- ENet's sockets: UDP only; the core gives numbers for addresses, never names ---- */

static struct sockaddr_in to_socket(const ENetAddress* a)
{
    struct sockaddr_in s;
    memset(&s, 0, sizeof s);
    s.sin_family = AF_INET;
    s.sin_port = htons(a->port);
    s.sin_addr.s_addr = a->host;
    return s;
}

static void from_socket(ENetAddress* a, const struct sockaddr_in* s)
{
    a->host = s->sin_addr.s_addr;
    a->port = ntohs(s->sin_port);
}

int enet_address_set_host_ip(ENetAddress* a, const char* name)
{
    struct in_addr in;
    if (!inet_aton(name, &in))
        return -1;
    a->host = in.s_addr;
    return 0;
}
int enet_address_set_host(ENetAddress* a, const char* name) { return enet_address_set_host_ip(a, name); }

int enet_address_get_host_ip(const ENetAddress* a, char* name, size_t length)
{
    const char* text = inet_ntoa((struct in_addr){ .s_addr = a->host });
    if (!text || strlen(text) >= length)
        return -1;
    strcpy(name, text);
    return 0;
}
int enet_address_get_host(const ENetAddress* a, char* name, size_t length) { return enet_address_get_host_ip(a, name, length); }

ENetSocket enet_socket_create(ENetSocketType type) { return socket(AF_INET, type == ENET_SOCKET_TYPE_DATAGRAM ? SOCK_DGRAM : SOCK_STREAM, 0); }

int enet_socket_bind(ENetSocket s, const ENetAddress* a)
{
    const ENetAddress any = { .host = ENET_HOST_ANY, .port = 0 };
    const struct sockaddr_in at = to_socket(a ? a : &any);
    return bind(s, (const struct sockaddr*)&at, sizeof at);
}

int enet_socket_get_address(ENetSocket s, ENetAddress* a)
{
    struct sockaddr_in at;
    socklen_t length = sizeof at;
    if (getsockname(s, (struct sockaddr*)&at, &length))
        return -1;
    from_socket(a, &at);
    return 0;
}

int enet_socket_set_option(ENetSocket s, ENetSocketOption option, int value)
{
    switch (option) {
    case ENET_SOCKOPT_NONBLOCK: {
        const int flags = fcntl(s, F_GETFL, 0);
        return flags < 0 ? -1 : fcntl(s, F_SETFL, value ? flags | O_NONBLOCK : flags & ~O_NONBLOCK) < 0 ? -1 : 0;
    }
    case ENET_SOCKOPT_BROADCAST: return 0;
    case ENET_SOCKOPT_RCVBUF: return setsockopt(s, SOL_SOCKET, SO_RCVBUF, &value, sizeof value) ? -1 : 0;
    case ENET_SOCKOPT_SNDBUF: return setsockopt(s, SOL_SOCKET, SO_SNDBUF, &value, sizeof value) ? -1 : 0;
    case ENET_SOCKOPT_REUSEADDR: return setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &value, sizeof value) ? -1 : 0;
    default: return -1;
    }
}

int enet_socket_get_option(ENetSocket s, ENetSocketOption option, int* value)
{
    socklen_t length = sizeof *value;
    return option == ENET_SOCKOPT_ERROR && !getsockopt(s, SOL_SOCKET, SO_ERROR, value, &length) ? 0 : -1;
}

/* ENet never uses these for UDP. */
int enet_socket_listen(ENetSocket s, int backlog) { return listen(s, backlog < 0 ? 1 : backlog); }
int enet_socket_connect(ENetSocket s, const ENetAddress* a) { (void)s; (void)a; return -1; }
ENetSocket enet_socket_accept(ENetSocket s, ENetAddress* a) { (void)s; (void)a; return ENET_SOCKET_NULL; }
int enet_socket_shutdown(ENetSocket s, ENetSocketShutdown how) { return shutdown(s, (int)how); }

void enet_socket_destroy(ENetSocket s)
{
    if (s != ENET_SOCKET_NULL)
        close(s);
}

/* One datagram, and a byte more to notice one that is too long. */
static uint8_t datagram[ENET_PROTOCOL_MAXIMUM_MTU + 1];

int enet_socket_send(ENetSocket s, const ENetAddress* a, const ENetBuffer* buffers, size_t count)
{
    size_t size = 0;
    for (size_t i = 0; i < count; i++) {
        if (buffers[i].dataLength > sizeof datagram - size)
            return -1;
        memcpy(datagram + size, buffers[i].data, buffers[i].dataLength);
        size += buffers[i].dataLength;
    }
    if (!a)
        return -1;
    const struct sockaddr_in to = to_socket(a);
    const ssize_t sent = sendto(s, datagram, size, 0, (const struct sockaddr*)&to, sizeof to);
    if (sent < 0)
        return errno == EWOULDBLOCK || errno == EAGAIN ? 0 : -1;
    return (int)sent;
}

/* 0: nothing there; -2: too long, which ENet passes over. */
int enet_socket_receive(ENetSocket s, ENetAddress* a, ENetBuffer* buffers, size_t count)
{
    struct sockaddr_in from;
    socklen_t length = sizeof from;
    memset(&from, 0, sizeof from);
    const ssize_t size = recvfrom(s, datagram, sizeof datagram, 0, (struct sockaddr*)&from, &length);
    if (size < 0)
        return errno == EWOULDBLOCK || errno == EAGAIN ? 0 : -1;
    size_t at = 0;
    for (size_t i = 0; i < count && at < (size_t)size; i++) {
        const size_t part = (size_t)size - at < buffers[i].dataLength ? (size_t)size - at : buffers[i].dataLength;
        memcpy(buffers[i].data, datagram + at, part);
        at += part;
    }
    if (at < (size_t)size)
        return -2;
    if (a)
        from_socket(a, &from);
    return (int)size;
}

/* Only asked with no time to wait. */
int enet_socket_wait(ENetSocket s, enet_uint32* condition, enet_uint32 timeout)
{
    (void)s;
    (void)timeout;
    *condition = ENET_SOCKET_WAIT_NONE;
    return 0;
}
int enet_socketset_select(ENetSocket most, ENetSocketSet* readable, ENetSocketSet* writable, enet_uint32 timeout)
{
    (void)most; (void)readable; (void)writable; (void)timeout;
    return -1;
}
