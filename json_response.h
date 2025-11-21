#ifndef JSON_RESPONSE
#define JSON_RESPONSE
#include <stdio.h>

#define CONFIG_KJSON_SMALLEST 0
#include "kiss-json/kJSON.h"

char json_buffer[10240] = {0};
kjson_t json = KJSON_INITIALISE(json_buffer, sizeof(json_buffer));
kjson_t *jsonHandle = &json;

void reply_hello() {
  kJSON_InitRoot(jsonHandle);
  kJSON_InsertString(jsonHandle, "eventType", "hello");
  kJSON_InsertUnsignedNumber(jsonHandle, "protocolVersion", 1);
  kJSON_InsertString(jsonHandle, "message", "OK");
  kJSON_ExitRoot(jsonHandle);
  printf("%s\n", json.root);
  fflush(stdout);
  // logg(json.root);
  json.tail = json.root;
  json.size = 0;
}

void reply_ok(char* type) {
  kJSON_InitRoot(jsonHandle);
  kJSON_InsertString(jsonHandle, "eventType", type);
  kJSON_InsertString(jsonHandle, "message", "OK");
  kJSON_ExitRoot(jsonHandle);
  printf("%s\r\n", json.root);
  fflush(stdout);
  json.tail = json.root;
  json.size = 0;
}

void reply_error(char* type, char* error_msg) {
  kJSON_InitRoot(jsonHandle);
  kJSON_InsertString(jsonHandle, "eventType", type);
  kJSON_InsertBoolean(jsonHandle, "error", true);
  kJSON_InsertString(jsonHandle, "message", error_msg);
  kJSON_ExitRoot(jsonHandle);
  printf("%s\r\n", json.root);
  fflush(stdout);
  json.tail = json.root;
  json.size = 0;
}

void reply_message(char* type, char* message) {
  kJSON_InitRoot(jsonHandle);
  kJSON_InsertString(jsonHandle, "eventType", type);
  kJSON_InsertString(jsonHandle, "message", message);
  kJSON_ExitRoot(jsonHandle);
  printf("%s\r\n", json.root);
  fflush(stdout);
  json.tail = json.root;
  json.size = 0;
}

void reply_describe_monitor(char* protocol) {
  kJSON_InitRoot(jsonHandle);
  kJSON_InsertString(jsonHandle, "eventType", "describe");
  kJSON_InsertString(jsonHandle, "message", "ok");
  kJSON_EnterObject(jsonHandle, "port_description");
  {
    kJSON_InsertString(jsonHandle, "protocol", protocol);
    kJSON_EnterObject(jsonHandle, "configuration_parameters");
    {

    }
    kJSON_ExitObject(jsonHandle);
  }
  kJSON_ExitObject(jsonHandle);
  kJSON_ExitRoot(jsonHandle);
  printf("%s\r\n", json.root);
  fflush(stdout);
  json.tail = json.root;
  json.size = 0;
}

#endif