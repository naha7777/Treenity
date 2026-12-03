CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Werror -pthread -Iinclude
LDLIBS   := -lrt

SERVER   := $(wildcard server.cpp)
CLIENT   := $(wildcard client.cpp)

all: server client

server: $(SERVER:.cpp=.o)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

client: $(CLIENT:.cpp=.o)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# test

clean:
	rm -f $(SERVER:.cpp=.o) $(CLIENT:.cpp=.o) server client

re: clean all

.PHONY: all clean re
