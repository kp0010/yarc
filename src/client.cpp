#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <sys/types.h>
#include <unistd.h>
const int max_message_size = 1 << 12;

int32_t write_all(int fd, char *buf, int n) {
    int rv;

    while (n > 0) {
        rv = write(fd, buf, n);
        if (rv < 0) {
            std::cerr << "Writing more than Requirement\n";
            return -1;
        }

        assert(rv <= n);

        n -= rv;
        buf += rv;
    }

    return 0;
}

int32_t read_full(int fd, char *buf, int n) {
    int rv;

    while (n > 0) {
        rv = read(fd, buf, n);
        if (rv < 0) {
            std::cerr << "Reading more than Requirement\n";
            return -1;
        }

        assert(rv <= n);

        n -= rv;
        buf += rv;
    }

    return 0;
}

int32_t request_response(int fd, const char* request) {
    // const char request[] = "HELLO WORLD";
    uint32_t len = (uint32_t)strlen(request);
    char w_bug[4 + max_message_size];

    memcpy(w_bug, &len, 4);
    memcpy(&w_bug[4], request, len);

    int32_t n = write_all(fd, w_bug, len+4);

    if (n < 0) {
        std::cerr << "Write()\n";
        std::exit(EXIT_FAILURE);
    }

    printf("Message Sent to Server: %.*s\n", len, &w_bug[4]);

    // char r_buf[4 + max_message_size];
    //
    // int32_t err = read_full(fd, r_buf, 4);
    // if (err) {
    //     // std::cerr << (errno == 0 ? "EOF" : "Int:Read_Full()\n");
    //     return err;
    // }
    //
    // memcpy(&len, r_buf, 4);
    //
    // if (len > max_message_size) {
    //     std::cerr << "Message size too Large: " << len << std::endl;
    //     return -1;
    // }
    //
    // err = read_full(fd, &r_buf[4], len);
    // if (err) {
    //     // std::cerr << (errno == 0 ? "EOF" : "Msg:Read_Full()\n");
    //     return err;
    // }
    //
    // printf("Message From Server: %.*s\n\n", len, &r_buf[4]);
    //
    return 0;
}

int main() {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
     
    if (fd < 0) {
        std::cerr << "Socket()\n";
        std::exit(EXIT_FAILURE);
    }

    struct sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(1234);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // 127.0.0.1

    int rv = connect(fd, (const struct sockaddr *)&addr, sizeof(addr));

    if (rv) {
        std::cerr << "Connect()\n";
        std::exit(EXIT_FAILURE);
    }

    // std::string w_msg = "{    \n    x: 159\n    y: 80\n    status: on\n}";
    // std::string w_msg = "HELLO WORLD FROM CLIENT";

    // char request[64];
    for (int i=1; i <= 100; i++) {
        std::string input;
        std::getline(std::cin, input);
        char *request = (char*)input.c_str();
        // snprintf(request, sizeof(request), "REQUEST NUMBER %d", i);
        request_response(fd, request);
    }

    close(fd);

    return 0;
}
