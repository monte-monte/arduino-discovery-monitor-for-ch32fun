
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "libusb.h"
#include "funmonitor.h"
#include "json_response.h"
#include "tcp_log.h"
#include "os_generic.h"

#define WCHCHECK(x) if( (status = x) ) { fprintf( stderr, "Bad USB Operation on " __FILE__ ":%d (%d)\n", __LINE__, status ); exit( status ); }

typedef enum {
  STATE_ALIVE = 0,
  STATE_IDLE = 1,
  STATE_RUN = 2,
  STATE_SYNC = 3,
  STATE_DEAD = 4,
} discovery_state_t;

discovery_state_t discovery_state;

libusb_context * usb_ctx = 0;
libusb_hotplug_callback_handle usb_callback_handle;

struct fun_device {
  libusb_device * dev;
  usb_address_t address;
  usb_id_t id;
  device_type_t * type;
  char serial[64];
  int n;
  bool connected;
};

#define DEV_LIST_SIZE 32

struct fun_device device_list[DEV_LIST_SIZE];

void device_send_sync(struct fun_device * device, bool add);

int usb_get_serial(libusb_device * dev, char * buffer, int size) {
  int ret = 0;
  libusb_device_handle *handle = NULL;
  struct libusb_device_descriptor desc;
  
  ret = libusb_get_device_descriptor(dev, &desc);
  if (ret < 0) {
    logg("[usb_get_serial]Failed to get a descriptor\n");
    return ret;
  }

  ret = libusb_open(dev, &handle);
  if (ret || !handle) {
      logg("[usb_get_serial]Cannot open device: %s\n", libusb_error_name(ret));
      return ret;
  }

  if (desc.iSerialNumber == 0) {
      logg("[usb_get_serial]Device does not have a serial number\n");
      ret = -1;
  } else {
      // Read the actual serial string
      ret = libusb_get_string_descriptor_ascii(handle, desc.iSerialNumber, (unsigned char *)buffer, size);
      if (ret < 0) {
          logg("[usb_get_serial]Error reading serial string: %s\n", libusb_error_name(ret));
      } 
      // else {
      //     logg("Serial Number: %s\n", serial_string);
      // }
  }

  libusb_close(handle);
  return ret;
}

int hotplug_callback(struct libusb_context *ctx, struct libusb_device *dev, libusb_hotplug_event event, void *user_data) {
  struct libusb_device_descriptor desc;
 
  (void)libusb_get_device_descriptor(dev, &desc);

  if (event == LIBUSB_HOTPLUG_EVENT_DEVICE_ARRIVED) {
    device_type_t * type = 0;
    usb_id_t connected_id = {.vid = desc.idVendor, .pid = desc.idProduct};
    // printf("%d\n", sizeof(filter_list)/sizeof(struct filter_item));
    for (int i = 0; i < sizeof(filter_list)/sizeof(struct filter_item); i++) {
      if (filter_list[i].id.id == connected_id.id) {
        type = filter_list[i].type;
        break;
      }
    }
    if (!type) return 0;
    for (int i = 0; i < DEV_LIST_SIZE; i++) {
      if (device_list[i].dev == NULL) {
        device_list[i].dev = dev;
        device_list[i].address.dev = libusb_get_device_address(dev);
        device_list[i].address.port = libusb_get_port_number(dev);
        device_list[i].address.bus = libusb_get_bus_number(dev);
        device_list[i].id.vid = desc.idVendor;
        device_list[i].id.pid = desc.idProduct;
        device_list[i].type = type;
        device_list[i].n = type->counter++;
        device_list[i].connected = true;
        // usb_get_serial(dev, device_list[i].serial, sizeof(device_list[i].serial));
        if (discovery_state == STATE_SYNC) device_send_sync(&device_list[i], true);
        // logg("discovery_state = %d\n", discovery_state);
        break;
      }
    }
  } else if (event == LIBUSB_HOTPLUG_EVENT_DEVICE_LEFT) {
    for (int i = 0; i < DEV_LIST_SIZE; i++) {
      if (device_list[i].dev == dev) {
        device_list[i].connected = false;
        if (discovery_state == STATE_SYNC) {
          device_send_sync(&device_list[i], false);
        }
        device_list[i].dev = NULL;
        device_list[i].type->counter--;
        break;
      }
    }
  }

  logg("Device %s: %04x:%04x\n", (event>1)?"disconneted":"connected", desc.idVendor, desc.idProduct );
 
  return 0;
}

int start_discovery() {
  int ret = 0;
  
  if (libusb_init(&usb_ctx)) {
    logg("[start_discovery]Failed to create libusb_ctx\n");
    return -1;
  }

  ret = libusb_hotplug_register_callback(usb_ctx, LIBUSB_HOTPLUG_EVENT_DEVICE_ARRIVED |
                                        LIBUSB_HOTPLUG_EVENT_DEVICE_LEFT, LIBUSB_HOTPLUG_ENUMERATE, LIBUSB_HOTPLUG_MATCH_ANY, LIBUSB_HOTPLUG_MATCH_ANY,
                                        LIBUSB_HOTPLUG_MATCH_ANY, hotplug_callback, NULL,
                                        &usb_callback_handle);
  if (ret) {
    logg("Error creating a hotplug callback - %s\n", libusb_error_name(ret));
    libusb_exit(usb_ctx);
    return -2;
  }

  // libusb_device **list;
	// ssize_t cnt = libusb_get_device_list(usb_ctx, &list);

  // ssize_t device_list_pos = 0;

	// for (ssize_t i = 0; i < cnt; i++) {
	// 	libusb_device *dev = list[i];
	// 	struct libusb_device_descriptor desc;
	// 	if (libusb_get_device_descriptor(dev, &desc)) continue;
  //   usb_id_t connected_id = {.vid = desc.idVendor, .pid = desc.idProduct};
		
  //   for (int i = 0; i < sizeof(filter_list)/sizeof(struct filter_item); i++) {
  //     if (filter_list[i].id.id == connected_id.id) {
  //       device_list[device_list_pos].dev = dev;
  //       device_list[device_list_pos].address.dev = libusb_get_device_address(dev);
  //       device_list[device_list_pos].address.port = libusb_get_port_number(dev);
  //       device_list[device_list_pos].address.bus = libusb_get_bus_number(dev);
  //       device_list[device_list_pos].id = connected_id;
  //       device_list[device_list_pos].type = filter_list[i].type;
  //       device_list[device_list_pos].n = filter_list[i].type->counter++;
  //       device_list[device_list_pos].connected = true;
  //       device_list_pos++;
  //       break;
  //     }
  //   }
	// }

  return 0;
}

void stop_discovery() {
  libusb_hotplug_deregister_callback(usb_ctx, usb_callback_handle);
  libusb_exit(usb_ctx);
}

void device_send_sync(struct fun_device * device, bool add) {
  char buf[256];
  kJSON_InitRoot(jsonHandle);

  if (add) kJSON_InsertString(jsonHandle, "eventType", "add");
  else kJSON_InsertString(jsonHandle, "eventType", "remove");
      
  kJSON_EnterObject(jsonHandle, "port");
  {
    sprintf(buf, "%s [%d]", device->type->name, device->n);
    kJSON_InsertString(jsonHandle, "address", buf);
    kJSON_InsertString(jsonHandle, "protocol", "minichlink");
    if (add) {
      kJSON_InsertString(jsonHandle, "protocolLabel", "USB (minichlink)");
      kJSON_InsertString(jsonHandle, "hardwareId", device->serial);
      kJSON_InsertString(jsonHandle, "label", device->type->name);
      kJSON_EnterObject(jsonHandle, "properties");
      {
        kJSON_InsertString(jsonHandle, "name", device->type->name);
        sprintf(buf, "0x%04x", device->id.vid);
        kJSON_InsertString(jsonHandle, "vid", buf);
        sprintf(buf, "0x%04x", device->id.pid);
        kJSON_InsertString(jsonHandle, "pid", buf);
        kJSON_InsertString(jsonHandle, "serialNumber", device->serial);
        kJSON_InsertString(jsonHandle, "command", device->type->cmd);
      }
      kJSON_ExitObject(jsonHandle);
    }
  }
  kJSON_ExitObject(jsonHandle);
  kJSON_ExitRoot(jsonHandle);
  printf("%s\r\n", json.root);
  fflush(stdout);
  json.tail = json.root;
  json.size = 0;
}

void device_list_send() {
  char buf[256];
  kJSON_InitRoot(jsonHandle);
  kJSON_InsertString(jsonHandle, "eventType", "list");
  kJSON_EnterArray(jsonHandle, "ports");
  for (int i = 0; i < DEV_LIST_SIZE; i++) {
    kJSON_EnterObject(jsonHandle, 0);
    {
      sprintf(buf, "%s [%d]", device_list[i].type->name, device_list[i].n);
      kJSON_InsertString(jsonHandle, "address", buf);
      kJSON_InsertString(jsonHandle, "label", device_list[i].type->name);
      kJSON_InsertString(jsonHandle, "protocol", "minichlink");
      kJSON_InsertString(jsonHandle, "protocolLabel", "minichlink");
      kJSON_InsertString(jsonHandle, "hardwareId", device_list[i].serial);
      kJSON_EnterObject(jsonHandle, "properties");
      {
        kJSON_InsertString(jsonHandle, "name", device_list[i].type->name);
        sprintf(buf, "0x%04x", device_list[i].id.vid);
        kJSON_InsertString(jsonHandle, "vid", buf);
        sprintf(buf, "0x%04x", device_list[i].id.pid);
        kJSON_InsertString(jsonHandle, "pid", buf);
        kJSON_InsertString(jsonHandle, "serialNumber", device_list[i].serial);
        kJSON_InsertString(jsonHandle, "command", device_list[i].type->cmd);
      }
      kJSON_ExitObject(jsonHandle);
    }
    kJSON_ExitObject(jsonHandle);
  }
  kJSON_ExitArray(jsonHandle);
  kJSON_ExitRoot(jsonHandle);
  printf("%s\r\n", json.root);
  fflush(stdout);
  json.tail = json.root;
  json.size = 0;
}

void parse_stdin() {
  int protocolv = 0;
  char buffer[256];
  char param1[128];
  
  fgets(buffer, sizeof(buffer), stdin);
  logg(buffer);
  if (sscanf(buffer, "HELLO %d \"%[^\"\r\n]\"", &protocolv, param1)) {
    reply_hello();
    // logg("HELLO %d, %s\n", protocolv, param1);
    discovery_state = STATE_IDLE;
  } else if (!strncmp(buffer, "START", 5)) {
    bool sync = !strncmp(buffer, "START_SYNC", 10);
    if (!start_discovery()) {
      if (sync) {
        discovery_state = STATE_SYNC;
        reply_ok("start_sync");
        OGSleep(1); // Otherwise arduino IDE misses first add messages, maybe increase if it still misses
        for (int i = 0; i < DEV_LIST_SIZE; i++) {
          if (device_list[i].dev) device_send_sync(&device_list[i], true);
        }
      } else {
        discovery_state = STATE_SYNC;
        reply_ok("start");
      }
    } else {
      if (sync) {
        reply_error("start_sync", "Failed to start discovery");
      } else {
        reply_error("start", "Failed to start discovery");
      }
      discovery_state = STATE_IDLE;
    }
  } else if (!strncmp(buffer, "LIST", 5)) {
    discovery_state = STATE_RUN;
    device_list_send();
  } else if (!strncmp(buffer, "START_SYNC", 10)) { // Remove as redundant later?
    reply_ok("start_sync");
    discovery_state = STATE_SYNC;
  } else if (!strncmp(buffer, "STOP", 4)) {
    stop_discovery();
    reply_ok("stop");
    discovery_state = STATE_IDLE;
  } else if (!strncmp(buffer, "QUIT", 4)) {
    reply_ok("quit");
    discovery_state = STATE_DEAD;
  } else {
    char reply_buffer[320];
    sprintf(reply_buffer, "Unknown command: %s", buffer);
    reply_error("command_error", reply_buffer);
  }
}

int main(int argc, char ** argv) {
  log_client_connect("127.0.0.1", 1234);
  while (1) {

    int in = 0;
    if ((in = check_stdin())) {
      parse_stdin();
    }
    if (usb_ctx) {
      // libusb_handle_events_completed(usb_ctx, NULL); // This is blocking (for 60 seconds?)
      libusb_handle_events_timeout_completed(usb_ctx, &(struct timeval){0, 10000}, NULL); // This is non-blocking (set non-zero interval to give some timeout)
    }
    // OGUSleep(10000); // Since we set timeout value for libusb event handle, we don't need sleep here
    
  }
}