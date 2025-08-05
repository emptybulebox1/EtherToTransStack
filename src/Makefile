CC		:= gcc
CFLAGS  := -g
LDFLAGS := -lpcap -pthread
INCLUDE :=-I src/include


files := $(shell find . -name "makefile" -o -name "Makefile")
files := $(filter-out ./Makefile, $(files))
#files := $(filter-out ./test/Makefile, $(files))

.PHONY: all
all:
	for i in $(files); do make -C `dirname $$i`; done

.PHONY: clean
clean:
	for i in $(files); do make -C `dirname $$i` clean; done

profile: CFLAGS  += -pg
profile: LDFLAGS += -pg
profile: 
	for i in $(files); do make profile -C `dirname $$i`; done