#include <cassert>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <iterator>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <sys/poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <unordered_map>
#include <utility>
#include <vector>


struct Conn {
    int fd = -1;

    // Event Requirement POLLIN, POLLOUT, POLLX
    bool want_read = false;
    bool want_write = false;
    bool want_close = false;

    // Buffer for data to be read and written 
    std::vector<uint8_t> incoming;
    std::vector<uint8_t> outgoing;
};


static void fd_set_non_blocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    flags |= O_NONBLOCK;
    fcntl(fd, F_SETFL, flags);

    // TODO: Handle errno
}

std::pair<std::vector<int>, std::vector<int>> check_ready_fds(std::vector<Conn> *read_conns, std::vector<Conn> *write_conns) {
    std::pair<std::vector<int>, std::vector<int>> ready_fds;

    // printf("sizes: %d  |  %d\n", std::size(*read_conns), std::size(*write_conns));

    if (std::size(*read_conns) == 0 && std::size(*write_conns) == 0)
        return ready_fds;

    int n_read_conns = std::size(*read_conns);
    int n_write_conns = std::size(*write_conns);

    // Read FDs
    struct pollfd read_req_pollfds[n_read_conns];

    for (int read_i=0; read_i < n_read_conns; read_i++)
      read_req_pollfds[read_i] = {(*read_conns)[read_i].fd, POLL_IN};

    int res = poll(read_req_pollfds, n_read_conns, 0);

    if (res < 0 && errno != 0) {
        std::cerr << "Error While Polling in Read\n";
        std::exit(EXIT_FAILURE);
    }

    for (const auto& read_req_pollfd: read_req_pollfds)
        if ((read_req_pollfd.revents & POLL_IN) > 0)
            ready_fds.first.push_back(read_req_pollfd.fd);

    /////////////////////////////////////////////////////////////

    // Write FDs
    struct pollfd write_req_pollfds[n_write_conns];

    for (int write_i=0; write_i < n_write_conns; write_i++)
      write_req_pollfds[write_i] = {(*write_conns)[write_i].fd, POLL_OUT};

    res = poll(write_req_pollfds, n_write_conns, 0);

    if (res < 0 && errno != 0) {
        std::cerr << "Error While Polling in Write\n";
        std::exit(EXIT_FAILURE);
    }

    for (const auto& write_req_pollfd: write_req_pollfds)
        if ((write_req_pollfd.revents & POLL_OUT) > 0)
            ready_fds.second.push_back(write_req_pollfd.fd);

    // if (std::size(ready_fds.first) > 0)
    //     printf("RETURNING: %d | %d\n", std::size(ready_fds.first), std::size(ready_fds.second));

    return ready_fds;
}

void single_read_write(int fd) {
    char r_buf[64] = {};

    ssize_t n = read(fd, &r_buf, sizeof(r_buf));

    if (n < 0) {
        std::cerr << "Read()\n";
        std::exit(EXIT_FAILURE);
    }

    printf("Message From Client: %s\n", r_buf);

    char w_buf[] = "HELLO FROM REDIS SERVER";

    n = write(fd, &w_buf, sizeof(w_buf));

    if (n < 0) {
        std::cerr << "Write()\n";
        std::exit(EXIT_FAILURE);
    }

    printf("Wrote to the Server Successfully\n");
}

int32_t read_full(int fd, char *buf, int n) {
    int rv;
    while (n > 0) {
        rv = read(fd, buf, n);
        if (rv <= 0) {
            // std::cerr << "Reading more than Requirement\n";
            return -1;
        }

        assert(rv <= n);

        n -= rv;
        buf += rv;
    }

    return 0;
}

int32_t write_all(int fd, char *buf, int n) {
    int rv;

    while (n > 0) {
        rv = write(fd, buf, n);
        if (rv <= 0) {
            // std::cerr << "Writing more than Requirement\n";
            return -1;
        }

        assert(rv <= n);

        n -= rv;
        buf += rv;
    }

    return 0;
}

const int max_message_size = 1 << 12;

int32_t single_request(int fd) {
    char r_buf[max_message_size + 4];

    int32_t err = read_full(fd, r_buf, 4);
    if (err) {
        // std::cerr << (errno == 0 ? "EOF" : "Int:Read_Full()\n");
        return err;
    }

    uint32_t len = 0;
    memcpy(&len, r_buf, 4);

    if (len > max_message_size) {
        std::cerr << "Message size too large: " << len << std::endl;
        return -1;
    }

    err = read_full(fd, &r_buf[4], len);

    if (err) {
        // std::cerr << (errno == 0 ? "EOF" : "Msg:Read_Full()\n");
        return err;
    }

    printf("\nMessage From Client: %.*s\n", len, &r_buf[4]);

    const char resp[] = "RESPONSE FROM SERVER";
    char w_buf[4 + sizeof(resp)];
    len = (uint32_t)strlen(resp);

    memcpy(w_buf, &len, 4);
    memcpy(&w_buf[4], resp, len);

    err = write_all(fd, w_buf, len+4);

    printf("Message Sent to Client: %.*s\n", len, &w_buf[4]);

    return err;
}

int main() {
    int fd = socket(AF_INET, SOCK_STREAM, 0);

    int val = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &val, sizeof(val));

    struct sockaddr_in addr = {};

    addr.sin_family = AF_INET;
    addr.sin_port = htons(1234);
    addr.sin_addr.s_addr = htonl(0);

    int rv = bind(fd, (const struct sockaddr *)&addr, sizeof(addr));

    if (rv) {
        std::cerr << "Bind(): " << errno << std::endl;
        std::exit(EXIT_FAILURE);
    }

    rv = listen(fd, SOMAXCONN);

    if (rv) {
        std::cerr << "Listen()\n";
        std::exit(EXIT_FAILURE);
    }
    printf("Binded and Listening Succesfully\n");

    fd_set_non_blocking(fd);

    std::vector<Conn> cli_cons;
    std::unordered_map<int, struct Conn*> fdToConn;

    int count = 0;

    for (;;) {
        struct sockaddr_in client_addr = {};
        socklen_t addr_len = sizeof(client_addr);
        int conn_fd = accept(fd, (struct sockaddr *)&client_addr, &addr_len);

        if (conn_fd < 0) {
            if (errno != EAGAIN) {
                std::cerr << "conn_fd: " << conn_fd << "  |  errno: " << errno << std::endl;
                std::cerr << "Client Acception Error\n";
                continue;
            }
        } else {
            printf("Connected To %d\n", conn_fd);

            fd_set_non_blocking(conn_fd);

            fdToConn[conn_fd] = new Conn{
                conn_fd, 
                true, false, false,
                {}, {}
            };

            cli_cons.push_back(*fdToConn[conn_fd]);

            count++;
        }

        std::vector<Conn> read_waiting;
        std::vector<Conn> write_waiting;
        std::vector<Conn> close_waiting;

        for (auto& cli_con: cli_cons) {
            if (cli_con.want_read == true) {
                read_waiting.push_back(cli_con);
            } if (cli_con.want_write == true) {
                write_waiting.push_back(cli_con);
            } if (cli_con.want_close == true) {
                close_waiting.push_back(cli_con);
            }
        }

        // printf("SIZE: %d\n", std::size(read_waiting));

        auto result = check_ready_fds(&read_waiting, &write_waiting);

        std::vector<int>read_ready_fds = result.first;
        std::vector<int>write_ready_fds = result.second;

        for (int read_fd: read_ready_fds) {
            struct Conn *curCon = fdToConn[read_fd];

            printf("CURCON: %d\n", curCon->fd);

            char read_buf[1024];

            int rv = read(curCon->fd, &read_buf, 1024);

            std::cout << rv << std::endl;

            if (rv < 0 && errno != EAGAIN) {
                std::cerr << "Error while Reading to Socket\n";
                continue;
            }

            if (std::size(curCon->incoming) > 1024)
                curCon->want_read = false;

            for (int i=0; i < rv; i++)
                printf("%d", read_buf[i]);

            printf("\n");

            for (int i=0; i < rv; i++)
                printf("%c", read_buf[i]);

            printf("\n");
            // printf("Read: %  |  From: %d\n", new std::string((*curCon).incoming.begin(), (*curCon).incoming.end()), curCon->fd);
        }

        // for (auto& cli_con: cli_cons) {
            // if (cli_con.want_read == true) {
        //         printf("READING %d\n", cli_con.fd);
        //
        //         int rv = read(cli_con.fd, &cli_con.incoming, sizeof(cli_con.incoming));
        //
        //         if (rv < 0 && errno != EAGAIN) {
        //             std::cerr << "Error while Reading to Socket\n";
        //             continue;
        //         }
        //
        //         if (std::size(cli_con.incoming) > 0)
        //             cli_con.want_read = false;
        //
        //     } if (cli_con.want_write == true) {
        //         int rv = write(cli_con.fd, &cli_con.outgoing, sizeof(cli_con.outgoing));
        //
        //         if (rv < 0 && errno != EAGAIN) {
        //             std::cerr << "Error when Writing from Socket\n";
        //             continue;
        //         }
        //     } if (cli_con.want_close == true) {
        //         int rv = close(cli_con.fd);
        //
        //         if (rv < 0 && errno != EAGAIN) {
        //             std::cerr << "Error when Closing the Socket\n";
        //             continue;
        //         }
        //     }
        // }


        // close(conn_fd);

        // printf("%d - %d    :    ", conn_fd, count);
        // printf("%i\n", htonl(client_addr.sin_addr.s_addr));
        // single_read_write(conn_fd);

        // for (;;) {
        //     int32_t err = single_request(conn_fd);
        //     if (err) {
        //         break;
        //     }
        // }

        // for (;;) {
        //     addr_len
        // }
    }

    close(fd);

    return 0;
}
