CC		:= gcc
CFLAGS  := -g
LDFLAGS := -lpcap -pthread
INCLUDE :=-I ../include

OBJ = arp.o device.o ip.o routing.o util.o
all: $(OBJ)
$(OBJ): %.o: %.c
	$(CC) -c $(CFLAGS) $< -o $@ ${LDFLAGS} ${INCLUDE}

clean:
	rm -f *.o

profile: CFLAGS  += -pg
profile: LDFLAGS += -pg
profile: all