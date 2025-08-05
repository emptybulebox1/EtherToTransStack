CC		:= gcc
CFLAGS  := -g
LDFLAGS := -lpcap -pthread
INCLUDE :=-I ../include

OBJ = device.o packetio.o util.o
all: $(OBJ)
$(OBJ): %.o: %.c
	$(CC) -c $(CFLAGS) $< -o $@ ${LDFLAGS} ${INCLUDE}

clean:
	rm -f *.o

profile: CFLAGS  += -pg
profile: LDFLAGS += -pg
profile: all