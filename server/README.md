# Jam server

PSPs and Vitas in a jam all connect out to this program. It puts everyone's changes in one order and passes
sounds along. Players don't open any ports; only the computer running the server does (TCP 7777).

## Run it

Linux, Raspberry Pi or a VPS:

    make -C server
    ./server/jam_server          # or: ./server/jam_server 9000

Allow TCP port 7777 in the firewall. At home, also forward that port on the router to this computer.
Then put the address in Menu > Jam online > Jam server (or `PSPFL/jam.txt`: `server=my.address.com`).
Everybody in a jam uses the same server.

To keep it running on a VPS (`/etc/systemd/system/jam.service`, then `systemctl enable --now jam`):

    [Service]
    ExecStart=/opt/psp-fl/server/jam_server
    DynamicUser=yes
    Restart=always
    [Install]
    WantedBy=multi-user.target

## Try it alone

`./server/jam_bot SERVER CODE` joins a room as a practice friend and adds hats and notes.

## Good to know

- Up to 128 rooms and 256 players. An edit is a few hundred bytes.
- Nothing is saved: a room is gone 30 minutes after the last player. If the server restarts, the PSPs open
  the room again by themselves with the same code.
- The connection is not encrypted (the PSP can't do modern encryption). Anyone with the code can join until the
  host locks the room (Menu > Jam online). Removing a player locks it too. A server restart unlocks rooms.
- Limits: 1 MB of song and 48 MB of sounds per room, 512 MB of sounds in total, 4 rooms and 8 connections per
  address, 20 connections per address per minute. With everything full it needs about 1 GB of memory.
- `tests/jam_abuse.c` checks these limits, the lock and who can remove whom
- `tests/jam_sim.c` runs thousands of made-up jams with lag and dropped connections;
  `tests/jam_fuzz.c` sends broken data; `tools/jam_live.sh` runs two copies of the app and the bot together.
