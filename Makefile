CXX = g++
# CXXFLAGS = -g -Wall -Wextra -Og
CXXFLAGS = -g -Og

SERVER_SRC = ./src/server.cpp
SERVER_OUT = serverMyRedis.out

CLIENT_SRC = ./src/client.cpp
CLIENT_OUT = clientMyRedis.out

.PHONY: all clean run server client

all: $(SERVER_OUT) $(CLIENT_OUT)

$(SERVER_OUT): $(SERVER_SRC)
	$(CXX) $(CXXFLAGS) $(SERVER_SRC) -o $(SERVER_OUT) $(LDFLAGS)

$(CLIENT_OUT): $(CLIENT_SRC)
	$(CXX) $(CXXFLAGS) $(CLIENT_SRC) -o $(CLIENT_OUT) $(LDFLAGS)

server: $(SERVER_OUT)
	./$(SERVER_OUT)

client: $(CLIENT_OUT)
	./$(CLIENT_OUT)

run: $(SERVER_OUT)
	./$(SERVER_OUT)

clean:
	rm -f $(SERVER_OUT) $(CLIENT_OUT)

