CC = gcc
CFLAGS = -Wall -Wextra -O2
TARGET = tsh
SRC = tsh.c

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET) *.o *~

