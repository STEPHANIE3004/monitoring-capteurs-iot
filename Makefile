CC     = gcc
CFLAGS = -Wall -std=c11
LDLIBS = -lm
TARGET = iot_sim

all: $(TARGET)
$(TARGET): firmware/capteurs_iot.c
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)
clean:
	rm -f $(TARGET)
run: all
	./$(TARGET)
.PHONY: all clean run
