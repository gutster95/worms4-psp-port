TARGET = w4me
OBJS = main.o
CFLAGS = -O2 -G0 -Wall -fno-pic -I/tmp/me-core
BUILD_PRX = 1
PSP_LARGE_MEMORY = 1
PSP_FW_VERSION = 660
LIBS = /tmp/me-core/build/libme-core.a /tmp/me-core/build/libme-core-lib.a -lpsppower -lpspkubridge
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
