CXX      := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Iinclude
LDFLAGS  := -lmysqlclient -lcrypto -pthread

skillswap_server: src/main.cpp src/workers.cpp include/db.h include/logic.h include/workers.h
	$(CXX) $(CXXFLAGS) src/main.cpp src/workers.cpp -o skillswap_server $(LDFLAGS)

clean:
	rm -f skillswap_server

.PHONY: clean