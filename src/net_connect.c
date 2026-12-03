#define _DEFAULT_SOURCE            /* getifaddrs(), IFF_LOOPBACK */
#define _POSIX_C_SOURCE 200809L    /* clock_gettime(), pthread_sigmask() */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include "net.h"

static void print_my_addresses(void) {
    struct ifaddrs *list, *it;
    if (getifaddrs(&list) != 0) return;
    printf("This computer's address:");
    for (it = list; it != NULL; it = it->ifa_next) {
        if (it->ifa_addr == NULL || it->ifa_addr->sa_family != AF_INET) continue;
        if (it->ifa_flags & IFF_LOOPBACK) continue;      /* skip 127.0.0.1 */
        char ip[INET_ADDRSTRLEN];
        struct sockaddr_in *a = (struct sockaddr_in *)it->ifa_addr;
        inet_ntop(AF_INET, &a->sin_addr, ip, sizeof ip);
        printf("  %s (%s)", ip, it->ifa_name);
    }
    printf("\n");
    freeifaddrs(list);
}

/* ---------- connecting ---------- */

int net_host(volatile sig_atomic_t *quit) {
    struct sockaddr_in addr, peer;
    socklen_t peer_len = sizeof peer;
    int yes = 1, fd;

    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) {
        perror("socket");
        return -1;
    }
    /* lets us host again right after a game; without it bind() fails with
       "Address in use" for about a minute (TIME_WAIT) */
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);

    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);     /* any network card */
    addr.sin_port = htons(NET_PORT);              /* network byte order */
    if (bind(srv, (struct sockaddr *)&addr, sizeof addr) < 0) {
        if (errno == EADDRINUSE)
            printf("Port %d is busy: is another game already hosting here?\n", NET_PORT);
        else
            perror("bind");
        close(srv);
        return -1;
    }
    if (listen(srv, 1) < 0) {
        perror("listen");
        close(srv);
        return -1;
    }

    print_my_addresses();
    printf("Waiting for the other computer to join on port %d (Ctrl+C to cancel)...\n",
           NET_PORT);
    fflush(stdout);

    /* Ctrl+C interrupts accept() with EINTR (no SA_RESTART), so we can stop */
    do {
        fd = accept(srv, (struct sockaddr *)&peer, &peer_len);
    } while (fd < 0 && errno == EINTR && !*quit);
    close(srv);                                   /* only one player joins */

    if (fd < 0) {
        if (!*quit) perror("accept");
        return -1;
    }
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof ip);
    printf("%s joined the game.\n", ip);
    return fd;
}

int net_join(const char *ip, volatile sig_atomic_t *quit) {
    struct sockaddr_in addr;

    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons(NET_PORT);
    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) {
        printf("\"%s\" is not an IPv4 address (example: 192.168.1.20).\n", ip);
        return -1;
    }

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return -1;
    }
    printf("Connecting to %s on port %d (Ctrl+C to cancel)...\n", ip, NET_PORT);
    fflush(stdout);
    if (connect(fd, (struct sockaddr *)&addr, sizeof addr) < 0) {
        if (!*quit) {
            printf("Could not connect: %s\n", strerror(errno));
            printf("Is the other computer hosting (option 5) and on the same network?\n");
        }
        close(fd);
        return -1;
    }
    printf("Connected.\n");
    return fd;
}
