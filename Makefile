CFLAGS=$(shell pkg-config --cflags libpulse-simple)
LIBS=$(shell pkg-config --libs libpulse-simple) -lm -lraylib

main: main.c
	gcc $(CFLAGS) -o main main.c $(LIBS)
