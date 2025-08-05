CC		:= gcc
CFLAGS  := -g
LDFLAGS := -lpcap -pthread
INCLUDE :=-I ../include

OBJ = tcp.o socket.o tcp_stack.o
all: $(OBJ)
$(OBJ): %.o: %.c
	$(CC) -c $(CFLAGS) $< -o $@ ${LDFLAGS} ${INCLUDE}

clean:
	rm -f *.o

profile: CFLAGS  += -pg
profile: LDFLAGS += -pg
profile: all