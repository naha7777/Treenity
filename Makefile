CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Werror -pthread -Iinclude -MMD -MP
LDLIBS   := -lrt

GTEST_DIR = googletest/googletest
GTEST_INCS = -I$(GTEST_DIR)/include -I$(GTEST_DIR)
GTEST_SRCS = $(GTEST_DIR)/src/gtest-all.cc

TEST_SRCS = tests/test_main.cpp tests/test_prefix.cpp src/prefix_tree.cpp
TEST_BIN = unit_tests

SERVER   := $(wildcard src/main_server.cpp)
CLIENT   := src/main_client.cpp

SERVER_COMMON := src/server.cpp src/topic.cpp src/utils.cpp src/subscriber.cpp src/hashmap.cpp src/prefix_tree.cpp
CLIENT_COMMON := src/utils.cpp src/client.cpp

all: server client

server: $(SERVER:.cpp=.o) $(SERVER_COMMON:.cpp=.o)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

client: $(CLIENT:.cpp=.o) $(CLIENT_COMMON:.cpp=.o)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

test:
	$(CXX) -std=c++17 -pthread $(GTEST_INCS) -Iinclude $(GTEST_SRCS) $(TEST_SRCS) -o $(TEST_BIN)
	./$(TEST_BIN)

clean:
	rm -f src/*.o src/*.d tests/*.o server client $(TEST_BIN)

re: clean all

-include $(wildcard src/*.d)

.PHONY: all clean re test
