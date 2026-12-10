# RCOM - Lab 2, Parte 1: aplicação de download FTP

CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -std=gnu11 -D_FILE_OFFSET_BITS=64
SRC_DIR = src
SRCS    = $(SRC_DIR)/main.c $(SRC_DIR)/url.c $(SRC_DIR)/ftp.c
HDRS    = $(SRC_DIR)/url.h $(SRC_DIR)/ftp.h
TARGET  = download

.PHONY: all clean run-anon run-auth

all: $(TARGET)

$(TARGET): $(SRCS) $(HDRS)
	$(CC) $(CFLAGS) -o $@ $(SRCS)

# Testes rápidos com servidores públicos 
run-anon: $(TARGET)
	./$(TARGET) ftp://ftp.up.pt/pub/archlinux/archive/iso/arch-0.8-base-i686.iso

run-auth: $(TARGET)
	./$(TARGET) ftp://demo:password@test.rebex.net/readme.txt

clean:
	rm -f $(TARGET)
