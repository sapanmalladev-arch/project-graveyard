CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11
LDFLAGS = -mwindows -lws2_32
OBJS    = main.o product.o billing.o report.o auth.o file_io.o utils.o web_server.o
TARGET  = inventory.exe

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS) $(LDFLAGS)

%.o: %.c $(wildcard *.h)
	$(CC) $(CFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f *.o $(TARGET)

.PHONY: all run clean
