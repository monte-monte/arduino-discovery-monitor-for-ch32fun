#ifndef FUNMONITOR_H
#define FUNMONITOR_H

#include <stdint.h>

static int check_stdin() __attribute__((used));
#if defined(WINDOWS) || defined(WIN32) || defined(_WIN32)
#include <windows.h>
#include <conio.h>

static int check_stdin(void) {
  DWORD bytesAvailable = 0;
  HANDLE hStdin = GetStdHandle(STD_INPUT_HANDLE);

  if (hStdin == INVALID_HANDLE_VALUE)
    return 0;

  DWORD mode;
  if (GetConsoleMode(hStdin, &mode)) {
    return _kbhit(); // Detects any keypresses, but ignores all non-keyboard inputs
  } else {
    // stdin is redirected (pipe or file)
    if (!PeekNamedPipe(hStdin, NULL, 0, NULL, &bytesAvailable, NULL))
      return 0;
    return bytesAvailable;
  }
}
#else
#include <sys/ioctl.h>

static int check_stdin() {
	int byteswaiting;
	ioctl(0, FIONREAD, &byteswaiting);
	return !!byteswaiting;
}
#endif

typedef union {
  struct {
    uint8_t dev;
    uint8_t port;
    uint8_t bus;
    uint8_t __reserved;
  };
  uint32_t full;
} usb_address_t;

typedef union {
  struct {
    uint16_t pid;
    uint16_t vid;
  };
  uint32_t id;
} usb_id_t;

typedef struct {
  char * name;
  char * cmd;
  int counter;
} device_type_t;

device_type_t dev_type_list[] = {
  {.name = "WCH USB ISP", .cmd = "-C isp"},
  {.name = "rv003usb", .cmd = "-C b003boot -c 0x1209d003"},
  {.name = "UIAP Pro Micro CH32V003", .cmd = "-C b003boot -c 0x1209b803"},
  {.name = "rvswdio programmer", .cmd = "-C esp32s2chfun"},
  {.name = "WCH LinkE", .cmd = "-C linke"},
};

struct filter_item {
  usb_id_t id;
  device_type_t * type;
};

struct filter_item filter_list[] = {
  {{.vid = 0x4348, .pid = 0x55e0}, &dev_type_list[0]}, // USB ISP
  {{.vid = 0x1a86, .pid = 0x55e0}, &dev_type_list[0]}, // USB ISP
  {{.vid = 0x1209, .pid = 0xd003}, &dev_type_list[1]}, // rv003boot
  {{.vid = 0x1209, .pid = 0xb803}, &dev_type_list[2]}, // rv003boot UIAP
  {{.vid = 0x1206, .pid = 0x5d10}, &dev_type_list[3]}, // rwswdio programmer
  {{.vid = 0x1a86, .pid = 0x8010}, &dev_type_list[4]}, // linkE
  {{.vid = 0x1a86, .pid = 0x8012}, &dev_type_list[4]}, // linkE in ARM mode
};

#define STR_(x) #x
#define STR(x) STR_(x)

#endif

