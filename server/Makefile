CORE = ../src/core/jam.c ../src/core/engine.c ../src/core/gb.c
CFLAGS = -O2 -std=gnu11 -Wall -I../src/core
all: jam_server jam_bot
jam_server: main.c jam_server.c jam_server.h ../src/core/jam_proto.h
	$(CC) $(CFLAGS) main.c jam_server.c -o $@
jam_bot: bot.c $(CORE)
	$(CC) $(CFLAGS) bot.c $(CORE) -lm -o $@
clean:
	rm -f jam_server jam_bot *.exe
