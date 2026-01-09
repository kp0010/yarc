#include <cassert>
#include <cerrno>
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
#include <sys/types.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <unordered_map>
#include <utility>
#include <vector>


struct Conn {
    int fd = -1;

    // Event Requirement POLLIN, POLLOUT, POLLCLS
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

void poll_fds(std::vector<struct pollfd>* pollfds) {
    int n_pollfds = std::size(*pollfds);

    if (n_pollfds == 0)
        return;

    int res = poll(pollfds->data(), n_pollfds, -1);

    if (res < 0 && errno != EINTR) {
        std::cerr << "Error While Polling\n";
        std::exit(EXIT_FAILURE);
    }
}

Conn* handle_accept(int fd) {
    struct sockaddr_in client_addr = {};
    socklen_t addr_len = sizeof(client_addr);
    int conn_fd = accept(fd, (struct sockaddr *)&client_addr, &addr_len);

    if (conn_fd < 0) {
        if (errno != EAGAIN) {
            std::cerr << "conn_fd: " << conn_fd << "  |  errno: " << errno << std::endl;
            std::cerr << "Client Acception Error\n";
            return nullptr;
        }
    } else {
        printf("Connected To %d\n", conn_fd);

        fd_set_non_blocking(conn_fd);

        return new Conn{
            conn_fd, 
            true, false, false,
            {}, {}
        };
    }

    return {};
}

void append_buffer(std::vector<u_int8_t>* buffer, u_int8_t data[1024], int len) {
    buffer->insert(buffer->end(), data, data + len);
}

void consume_buffer(std::vector<u_int8_t>* buffer, int len) {
    buffer->erase(buffer->begin(), buffer->begin() + len);
}

bool attempt_parsing(Conn *conn) {
    // Read More to get the length
    if (conn->incoming.size() < 4)
        return false;

    uint32_t len = -1;
    memcpy(&len, conn->incoming.data(), 4);

    // Read More to get the complete message with length len
    if (conn->incoming.size() < 4 + len)
        return false;

    uint8_t *request = &conn->incoming[4];

    for (int i = 0; i < len; i++) 
        printf("%c", conn->incoming[i+4]);
    printf("\n");

    append_buffer(&conn->outgoing, (uint8_t*) &len, 4);
    append_buffer(&conn->outgoing, request, len);

    consume_buffer(&conn->incoming, 4 + len);

    return true;
}

int handle_read(Conn* conn) {
    u_int8_t read_buf[1024];

    int rv = read(conn->fd, &read_buf, 1024);

    if (rv < 0 && errno != EAGAIN) {
        conn->want_close = true;
        std::cerr << "Error while Reading to Socket\n";
        return rv;
    }

    if (rv > 0) {
        append_buffer(&conn->incoming, read_buf, rv);

        std::cout << "Received From " << conn->fd << ": ";

        attempt_parsing(conn);

        if (conn->outgoing.size() > 0) {
            conn->want_write = true;
            conn->want_read = false;
        }
    }

    return rv;
}

int handle_write(Conn* conn) {
    assert(conn->outgoing.size() > 0);

    int rv = write(conn->fd, conn->outgoing.data(), conn->outgoing.size());

    if (rv < 0) {
        conn->want_close = true;
        std::cerr << "Error when Writing from socket" << std::endl;
        // exit(EXIT_FAILURE);
        return rv;
    }

    consume_buffer(&conn->outgoing, rv);

    if (conn->incoming.size() == 0) {
        conn->want_read = true;
        conn->want_write = false;
    }

    return rv;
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

    std::unordered_map<int, struct Conn*> fdToConn;
    std::vector<struct pollfd> pollfds;

    fdToConn[fd] = new Conn {
        fd,
        true, false, false,
        {}, {}
    };

    for (;;) {
        pollfds.clear();

        pollfds.push_back((struct pollfd){fd, POLLIN, 0});

        for (const auto& cli_con: fdToConn) {
            if (cli_con.first == fd) continue;

            pollfds.push_back({
                cli_con.first,
                static_cast<short>((cli_con.second->want_read ? POLLIN:0) | (cli_con.second->want_write ? POLLOUT:0))
            });
        }

        poll_fds(&pollfds);

        if (pollfds[0].revents & POLLIN)
            if (Conn* new_con = handle_accept(fd))
                fdToConn[new_con->fd] = new_con;

        for (int i = 1; i < std::size(pollfds); i++) {
            Conn* cur_con = fdToConn[pollfds[i].fd];

            if (pollfds[i].revents & POLLERR || cur_con->want_close) {
                close(cur_con->fd);
            } else if (pollfds[i].revents & POLLIN) {
                handle_read(cur_con);
            } else if (pollfds[i].revents & POLLOUT) {
                handle_write(cur_con);
            }

        }
    }

    close(fd);

    return 0;
}
