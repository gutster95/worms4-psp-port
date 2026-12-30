TARGET = w4boot
OBJS = main.o kernel.o hooks.o hw.o gfx.o pad.o fast.o ../core/emu.o ../core/tramp.o
CFLAGS = -O2 -G0 -Wall
ifdef TRACEC
CFLAGS += -DTRACEC -fsanitize-coverage=trace-pc
endif
ifdef EXTRA
CFLAGS += $(EXTRA)
endif
ifdef DRAWLOG
CFLAGS += -DDRAWLOG
endif
BUILD_PRX = 1
PSP_FW_VERSION = 660
LIBS = -lpspgu -lpspctrl -lpspge -lpspdisplay -lpsppower -lm
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = W4 boot
PSP_LARGE_MEMORY = 1
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

$(OBJS): boot.h ../core/emu.h ../core/watchdog.h
