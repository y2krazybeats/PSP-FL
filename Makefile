# PSP build (pspdev). Produces EBOOT.PBP.
TARGET = PSPFL
SRC = $(wildcard src/core/*.c) $(wildcard src/syrum/*.c) $(wildcard src/mp3/*.c) $(wildcard src/ui/*.c) src/plat/plat_psp.c
OBJS = $(SRC:.c=.o)
INCDIR = src/plat src/core src/syrum src/mp3 src/ui
CFLAGS = -O2 -G0 -Wall -Wno-format-truncation -std=gnu11 -mno-check-zero-division $(TESTFLAGS)
CXXFLAGS = $(CFLAGS)
ASFLAGS = $(CFLAGS)
LIBS = -lpspgu -lpspaudio -lpsppower -lpspctrl -lpspdisplay -lpspusb -lpspusbstor -lpspkubridge -lpspnet_inet -lpsputility -lpspwlan -lm
BUILD_PRX = 1
PSP_LARGE_MEMORY = 1
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = PSP-FL
PSP_EBOOT_ICON = assets/ICON0.PNG
PSP_EBOOT_PIC1 = assets/PIC1.PNG
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
