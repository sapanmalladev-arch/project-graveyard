CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11
OBJS    = main.o product.o billing.o report.o auth.o file_io.o utils.o
TARGET  = inventory

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS)

%.o: %.c $(wildcard *.h)
	$(CC) $(CFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f *.o $(TARGET)

.PHONY: all run clean
