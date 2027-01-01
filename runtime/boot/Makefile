TARGET = w4boot
OBJS = main.o kernel.o hooks.o hw.o gfx.o pad.o fast.o me.o sal.o snd.o save.o movie.o ../core/emu.o ../core/tramp.o
CFLAGS = -O2 -G0 -Wall -ffunction-sections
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
ME = ../../build/me-core
LIBS = $(ME)/build/libme-core.a $(ME)/build/libme-core-lib.a -lpspkubridge -lpspsystemctrl_user -lpspgu -lpspctrl -lpspaudio -lpspge -lpspdisplay -lpsppower -lpsputility -lm
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = W4 boot
PSP_LARGE_MEMORY = 1
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

# our functions in the order of own_order.txt (tools/run/layout_all.sh), at the very front: where they lie decides about misses of the instruction cache
LDFLAGS := $(subst -T$(PSPSDK)/lib/linkfile.prx,-Tordered.ld,$(LDFLAGS))
main.o: ordered.ld
ordered.ld: own_order.txt $(PSPSDK)/lib/linkfile.prx
	sed -e 's/^.*$$/    *(.text.&)/' own_order.txt > order.tmp
	sed -e '/_ftext = \. ;/r order.tmp' $(PSPSDK)/lib/linkfile.prx > $@; rm -f order.tmp

$(OBJS): boot.h switches.h ../core/emu.h ../core/watchdog.h

# runs on the Media Engine: no calls into libc, not even made by the compiler
me.o snd.o: CFLAGS += -fno-pic -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns -fno-sanitize-coverage=trace-pc -I$(ME)
me.o gfx.o main.o sal.o: me.h
me.o sal.o snd.o: snd.h
save.o: save_icon.h
movie.o: CFLAGS += -ffast-math
