CFLAGS = -Wall -Wextra -g -Werror -Wno-error=unused-variable
CC = g++

all: server subscriber

common.o: common.cpp common.h
	$(CC) $(CFLAGS) -c common.cpp

server: server.cpp common.o
	$(CC) $(CFLAGS) -o server server.cpp common.o

subscriber: subscriber.cpp common.o
	$(CC) $(CFLAGS) -o subscriber subscriber.cpp common.o

clean:
	rm -f server subscriber *.o