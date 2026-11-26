CC ?= cc
CFLAGS ?= -Wall -Wextra -std=c17 -g

PROGRAMS = netpipe-server netpipe-client
OBJECTS = pipeline.o server.o client.o

.PHONY: all clean

all: $(PROGRAMS)

netpipe-server: server.o pipeline.o
	$(CC) $(CFLAGS) -o $@ $^
	
netpipe-client: client.o
	$(CC) $(CFLAGS) -o $@ $^
	
server.o: server.c pipeline.h
	$(CC) $(CFLAGS) -c -o $@ server.c
	
client.o: client.c
	$(CC) $(CFLAGS) -c -o $@ client.c
	
pipeline.o: pipeline.c pipeline.h
	$(CC) $(CFLAGS) -c -o $@ pipeline.c
	
clean:
	rm -f $(PROGRAMS)
	rm -f $(OBJECTS)
