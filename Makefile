TOOLS:=funmonitor fundiscovery hotplug

CFLAGS:=-O0 -g3 -Wall -Wno-unused-function -I.
MONITOR_S:=funmonitor.c kiss-json/kJSON.c
DISCOVERY_S:=fundiscovery.c kiss-json/kJSON.c
HOTPLUG_S:=libusb_hotplug.c kiss-json/kJSON.c
H_S:=libusb.h funmonitor.h kiss-json/kJSON.h

CFLAGS_WINDOWS:=-Os -s -Wall -D_WIN32_WINNT=0x0600 -I. -Wall -ffunction-sections -DDISABLE_LOG=1
LDFLAGS_WINDOWS:=-L. -lpthread -lusb-1.0 -lsetupapi -lws2_32 -L./libusb-1.0.30-mingw64/static -Wl,--gc-sections
ifeq ($(OS),Windows_NT)
	TOOLS:=funmonitor.exe fundiscovery.exe
else
	OS_NAME := $(shell uname -s | tr A-Z a-z)
	ifeq ($(OS_NAME),linux)
		LDFLAGS:=-lpthread -lusb-1.0 -ludev
	endif
	ifeq ($(OS_NAME),darwin)
		# Use ARCH flag (e.g. x86_64 or arm64) if given externally, otherwise empty
		ifdef ARCH
			ARCHFLAG := -arch $(ARCH)
		else
			ARCHFLAG :=
		endif
		# Use custom libusb includes/libs if provided, otherwise pkg-config will find it
		ifeq ($(strip $(LIBUSB_INCS)),)
			LIBUSB_INCS := $(shell pkg-config --cflags libusb-1.0)
		endif
		ifeq ($(strip $(LIBUSB_LIBS)),)
			LIBUSB_LIBS := $(shell pkg-config --libs libusb-1.0)
		endif

		LDFLAGS := -lpthread -framework CoreFoundation -framework IOKit -framework Security $(LIBUSB_LIBS)
		CFLAGS := $(ARCHFLAG) -O0 -Wall -Wno-asm-operand-widths -Wno-deprecated-declarations -Wno-deprecated-non-prototype -D__MACOSX__ -Dfunmonitor -DCH32V003 -I. $(LIBUSB_INCS)
	endif
endif

all : $(TOOLS)

# will need mingw-w64-x86-64-dev gcc-mingw-w64-x86-64
hotplug.exe : $(HOTPLUG_S) $(H_S) Makefile
	x86_64-w64-mingw32-gcc -o $@ $(HOTPLUG_S) $(LDFLAGS_WINDOWS) $(CFLAGS_WINDOWS)

fundiscovery.exe : $(DISCOVERY_S) $(H_S) Makefile
	x86_64-w64-mingw32-gcc -o $@ $(DISCOVERY_S) $(LDFLAGS_WINDOWS) $(CFLAGS_WINDOWS)

funmonitor.exe : $(MONITOR_S) $(H_S) Makefile
	x86_64-w64-mingw32-gcc -o $@ $(MONITOR_S) $(LDFLAGS_WINDOWS) $(CFLAGS_WINDOWS)

funmonitor : $(MONITOR_S) $(H_S) Makefile
	gcc -o $@ $(MONITOR_S) $(LDFLAGS) $(CFLAGS) $(INCS)

fundiscovery : $(DISCOVERY_S) $(H_S) Makefile
	gcc -o $@ $(DISCOVERY_S) $(LDFLAGS) $(CFLAGS) $(INCS)

hotplug : $(HOTPLUG_S) $(H_S) Makefile
	gcc -o $@ $(HOTPLUG_S) $(LDFLAGS) $(CFLAGS) $(INCS)

clean :
	rm -rf $(TOOLS) funmonitor.exe fundiscovery.exe hotplug.exe
