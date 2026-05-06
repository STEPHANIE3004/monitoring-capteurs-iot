CC     = gcc
CFLAGS = -Wall -std=c11 -lm
TARGET = iot_sim

all: $(TARGET)
$(TARGET): firmware/capteurs_iot.c
	$(CC) $(CFLAGS) -o $@ $^
clean:
	rm -f $(TARGET)
run: all
	./$(TARGET)
.PHONY: all clean run
