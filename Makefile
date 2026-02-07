# Variables for paths
OPENSSL_PATH = /opt/homebrew/opt/openssl@3
READLINE_PATH = /opt/homebrew/opt/readline
CC = gcc
CFLAGS = -I$(OPENSSL_PATH)/include -I$(READLINE_PATH)/include -Wall -g
LDFLAGS = -L$(OPENSSL_PATH)/lib -L$(READLINE_PATH)/lib -lssl -lcrypto -lreadline

# The target executable
TARGET = ftps96

# Object files
OBJS = ftps96.o ftp_commands.o io.o net.o autocomplete.o local_commands.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) -o $@ $^ $(LDFLAGS)

ftps96.o: ftps96.c
	$(CC) $(CFLAGS) -c ftps96.c

ftp_commands.o: ftp_commands.c ftp_commands.h
	$(CC) $(CFLAGS) -c ftp_commands.c

io.o: io.c io.h
	$(CC) $(CFLAGS) -c io.c

net.o: net.c net.h
	$(CC) $(CFLAGS) -c net.c

autocomplete.o: autocomplete.c autocomplete.h
	$(CC) $(CFLAGS) -c autocomplete.c

local_commands.o: local_commands.c local_commands.h
	$(CC) $(CFLAGS) -c local_commands.c

clean:
	rm -f $(TARGET) $(OBJS)

.PHONY: all clean