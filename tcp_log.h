#ifndef TCP_LOG
#define TCP_LOG

#if (DISABLE_LOG) || defined(WINDOWS) || defined(WIN32) || defined(_WIN32)
#if !(DISABLE_LOG) || !defined(DISABLE_LOG)
#define logg(format, ...) fprintf(stderr, format, ##__VA_ARGS__)
#else
#define logg(...)
#endif
#define log_client_connect(...)
#else

#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <stdarg.h>

#define MAX_CLIENT_NUM 3
#if !defined(LOG_SERVER) && !defined(LOG_CLIENT)
#define LOG_SERVER 1
#endif
#ifndef LOG_CLIENT
#define LOG_CLIENT 1
#endif
#ifndef LOG_CONSOLE
#define LOG_CONSOLE 0
#endif

struct log_server {
  int socket;
  uint16_t port;
  pthread_t thread;
  pthread_mutex_t mutex;
  int clients_number;
  int client_list[MAX_CLIENT_NUM];
  bool running;
} server;

void * log_server_loop(void * args) {
  while (true) {
    if (server.clients_number < MAX_CLIENT_NUM) {
      int client_socket = accept(server.socket, NULL, NULL);
      if (client_socket < 0) continue;

      char message[] = "Welcome to a log server!\n";
      send(client_socket, message, strlen(message), 0);
      pthread_mutex_lock(&server.mutex);
      for (int i = 0; i < sizeof(server.client_list); i++) {
        if (server.client_list[i] == -1) {
          server.client_list[i] = client_socket;
          server.clients_number++;
          break;
        }
      }
      pthread_mutex_unlock(&server.mutex);
    }
  }
  return NULL;
}

int log_server_start(uint16_t port) {
  if (server.running) return -2;
  server.socket = socket(AF_INET, SOCK_STREAM, 0);
  if (server.socket == -1) {
    fprintf(stderr, "[LOG SERVER]Failed to get socket\n");
    return -1;
  }
  server.port = port;
  server.clients_number = 0;
  for (int i = 0; i < sizeof(server.client_list); i++) {
    server.client_list[i] = -1;
  }

  struct sockaddr_in address;
  address.sin_family = AF_INET;
  address.sin_port = htons(port); // Port 8080
  address.sin_addr.s_addr = INADDR_ANY;

  // Bind server_socket to address
  if (bind(server.socket, (struct sockaddr *) &address, sizeof(address))) {
    fprintf(stderr, "[LOG SERVER]Failed to bind to address\n");
    goto failed;
  }

  // Listen for clients and allow the accept function to be used
  if (listen(server.socket, MAX_CLIENT_NUM)) {
    fprintf(stderr, "[LOG SERVER]Failed to listen socket\n");
    goto failed;
  }

  if (pthread_mutex_init(&server.mutex, NULL)) {
    fprintf(stderr, "[LOG SERVER]Failed to init mutex\n");
    goto failed;
  }

  if (pthread_create(&server.thread, NULL, &log_server_loop, NULL)) {
    fprintf(stderr, "[LOG SERVER]Failed to create server thread\n");
    goto failed;
  }

  server.running = true;
  return 0;
failed:
  close(server.socket);
  return -1;
}

void log_server_stop() {
  if (!server.running) return;
  pthread_cancel(server.thread);
  pthread_mutex_destroy(&server.mutex);
  close(server.socket);
  server.running = false;
}

struct log_client {
  int socket;
  struct sockaddr_in addr;
  bool connected;
} client;

int log_client_connect(char * address, uint16_t port) {
  int ret = 0;

  client.addr.sin_family = AF_INET;
  client.addr.sin_port = htons(port); // Port 8080
  client.addr.sin_addr.s_addr = inet_addr(address);

  if (client.addr.sin_addr.s_addr == -1) {
    return -1;
  }

  client.socket = socket(AF_INET, SOCK_STREAM, 0);
  if (client.socket == -1) {
    fprintf(stderr, "[LOG CLIENT]Failed to get socket\n");
    return -1;
  }

  ret = connect(client.socket, (struct sockaddr*)&client.addr, sizeof(struct sockaddr));

  if (!ret) {
    client.connected = true;
    fprintf(stderr, "[LOG CLIENT]Connected to %s:%d\n", address, port);
    char msg[] = "Logger connected\n";
    send(client.socket, msg, strlen(msg), 0);
  } else {
    close(client.socket);
    fprintf(stderr, "[LOG CLIENT]Failed to connect to %s:%d\n", address, port);
  }
  
  return ret;
}

void log_client_disconnect() {
  close(client.socket);
  client.connected = false;
}

void log_server_send(char * msg, int len) {
  if (!server.running) return;
  for (int i = 0; i < sizeof(server.client_list); i++) {
    if (server.client_list[i] > -1) {
      send(server.socket, msg, len, 0);
    }
  }
}

void log_client_send(char * msg, int len) {
  if (!client.connected) return;
  send(client.socket, msg, len, 0);
}

void logg(const char *format, ...) {
#if (LOG_SERVER) || (LOG_CLIENT) || (LOG_CONSOLE)
  char buf[512];
	va_list args;
	va_start(args, format);
	int n = vsnprintf(buf, sizeof(buf), format, args);
	va_end(args);
#if (LOG_CONSOLE)
  write(LOG_CONSOLE, buf, n);
#endif
#if (LOG_SERVER)
	log_server_send(buf, n);
#endif
#if (LOG_CLIENT)
	log_client_send(buf, n);
#endif
#endif
}
#endif
#endif