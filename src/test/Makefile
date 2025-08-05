CC		:= gcc
LDFLAGS := -lpcap -pthread
INCLUDE :=-I ../include

files := $(shell find ../ -name "*.o")
OBJ = echo_client echo_server
all: $(OBJ)
$(OBJ): % : %.c
	$(CC) $(CFLAGS) $< $(files) -o $@ ${LDFLAGS} ${INCLUDE}

clean:
	rm -f $(OBJ)