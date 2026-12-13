CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Werror -pthread -Iinclude
LDLIBS   := -lrt

GTEST_DIR = googletest/googletest
GTEST_INCS = -I$(GTEST_DIR)/include -I$(GTEST_DIR)
GTEST_SRCS = $(GTEST_DIR)/src/gtest-all.cc $(GTEST_DIR)/src/gtest_main.cc

TEST_SRCS = tests/test_prefix.cpp src/PrefixTrie.cpp
TEST_BIN = unit_tests

SERVER   := $(wildcard src/server.cpp)
CLIENT   := $(wildcard src/client.cpp)

all: server client

server: $(SERVER:.cpp=.o)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

client: $(CLIENT:.cpp=.o)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

test:
	$(CXX) -std=c++17 -pthread $(GTEST_INCS) -Iinclude $(GTEST_SRCS) $(TEST_SRCS) -o $(TEST_BIN)
	./$(TEST_BIN)

clean:
	rm -f $(SERVER:.cpp=.o) $(CLIENT:.cpp=.o) server client $(TEST_BIN)

re: clean all

.PHONY: all clean re test
