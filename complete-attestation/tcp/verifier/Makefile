CC = gcc
CFLAGS = -Wall -Iinc

TARGET = bin/verifier
SRC = src/attestation.c src/main.c src/memory.c src/puf.c src/resource.c src/tcp.c src/utility.c
LIBS = -lm -lssl -lcrypto

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p bin
	$(CC) $(CFLAGS) -o $(TARGET) $(SRC) $(LIBS)

clean:
	rm -rf bin

.PHONY: all clean