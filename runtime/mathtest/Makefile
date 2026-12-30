TARGET = w4math
OBJS = main.o ../core/emu.o ../core/tramp.o
CFLAGS = -O2 -G0 -Wall
BUILD_PRX = 1
PSP_FW_VERSION = 660
LIBS = -lpsppower -lm
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = W4 test
PSP_LARGE_MEMORY = 1
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
