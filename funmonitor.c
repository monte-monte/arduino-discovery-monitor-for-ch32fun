#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include <getopt.h>
// #include <pthread.h>

#include "funmonitor.h"
#include "json_response.h"
#include "tcp_log.h"
#include "os_generic.h"

#if defined( WIN32 ) || defined( _WIN32 )
#include <winsock2.h>
#define Socket_t SOCKET
#define SocketAddrIn_t SOCKADDR_IN
#define SocketAddr_t SOCKADDR
#else
#include <arpa/inet.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int Socket_t;
typedef struct sockaddr_in SocketAddrIn_t;
typedef struct sockaddr SocketAddr_t;

#ifdef __linux__
#include <linux/in.h>
#elif defined(__APPLE__)
#include <netinet/in.h>
#endif
#endif

typedef struct {
#ifdef _WIN32
    HANDLE hProcess;
    HANDLE hStdinWrite;
    HANDLE hStdoutRead;
#else
    pid_t pid;
    int fd_in;
    int fd_out;
#endif
} Process_t;

int process_run(Process_t * p, const char * cmd) {
  #ifdef _WIN32
    SECURITY_ATTRIBUTES sa = { sizeof(SECURITY_ATTRIBUTES), NULL, TRUE };
    HANDLE hStdoutReadTmp, hStdoutWrite, hStdinRead, hStdinWriteTmp;

    if (!CreatePipe(&hStdoutReadTmp, &hStdoutWrite, &sa, 0)) return -1;
    if (!CreatePipe(&hStdinRead, &hStdinWriteTmp, &sa, 0)) return -1;

    // Ensure parent can read/write only correct ends
    SetHandleInformation(hStdoutReadTmp, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(hStdinWriteTmp, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si);
    si.hStdInput  = hStdinRead;
    si.hStdOutput = hStdoutWrite;
    si.hStdError  = hStdoutWrite;
    si.dwFlags |= STARTF_USESTDHANDLES;

    // Start child
    if (!CreateProcessA(NULL, (LPSTR)cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(hStdoutReadTmp); CloseHandle(hStdoutWrite);
        CloseHandle(hStdinRead); CloseHandle(hStdinWriteTmp);
        return -1;
    }

    CloseHandle(hStdoutWrite);
    CloseHandle(hStdinRead);

    p->hProcess = pi.hProcess;
    p->hStdoutRead = hStdoutReadTmp;
    p->hStdinWrite = hStdinWriteTmp;

    return 0;
#else
    int inpipe[2], outpipe[2];
    if (pipe(inpipe) < 0 || pipe(outpipe) < 0) return -1;

    pid_t pid = fork();
    if (pid < 0) {
      close(inpipe[0]);
      close(inpipe[1]);
      close(outpipe[0]);
      close(outpipe[1]);
      return -1;
    }

    if (pid == 0) {
      dup2(inpipe[0], STDIN_FILENO);
      dup2(outpipe[1], STDOUT_FILENO);
      dup2(outpipe[1], STDERR_FILENO);
      close(inpipe[1]);
      close(outpipe[0]);

      for (int i = 3; i < 256; i++) close(i);
      execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
      
      _exit(127);
    }

    close(inpipe[0]);
    close(outpipe[1]);

    p->pid = pid;
    p->fd_in = inpipe[1];
    p->fd_out = outpipe[0];
    return 0;
#endif
}

void process_write(Process_t *p, const char *data, int len) {
#ifdef _WIN32
    DWORD written;
    WriteFile(p->hStdinWrite, data, (DWORD)len, &written, NULL);
#else
    write(p->fd_in, data, len);
#endif
}

// Read from the process stdout
int process_read(Process_t *p, char *buf, int size) {
#ifdef _WIN32
  DWORD read = 0;
  if (!ReadFile(p->hStdoutRead, buf, size - 1, &read, NULL) || read == 0)
      return 0;
  return (int)read;
#else
  int n = read(p->fd_out, buf, size - 1);
  if (n <= 0) return 0;
  return n;
#endif
}

void process_close(Process_t *p) {
#ifdef _WIN32
  fprintf(stderr, "closing process\n");
  CloseHandle(p->hStdinWrite);
  fprintf(stderr, "closed stdin\n");
  CloseHandle(p->hStdoutRead);
  fprintf(stderr, "closed stdout\n");
  TerminateProcess(p->hProcess, 0);
  // WaitForSingleObject(p->hProcess, 5000);
  fprintf(stderr, "waited for process\n");
  CloseHandle(p->hProcess);
  fprintf(stderr, "closed process\n");
#else
  close(p->fd_in);
  close(p->fd_out);
  waitpid(p->pid, NULL, 0);
#endif
}

typedef struct {
  Socket_t sock;
  SocketAddrIn_t * addr;
  bool connected;
} ServerCtx_t;

SocketAddrIn_t * address_create(const char * addr, const char * port) {
  SocketAddrIn_t * address = malloc(sizeof(SocketAddrIn_t));
  memset(address, 0, sizeof(SocketAddrIn_t));
  
  if (!address) return NULL;
  
  address->sin_family = AF_INET;  // IPv4
  address->sin_addr.s_addr = inet_addr(addr);
  if (address->sin_addr.s_addr == INADDR_NONE) {
    logg("[address_create]Wrong address!\n");
    return NULL;
  }
  address->sin_port = htons(atoi(port));
  return address;
}

void server_disconnect(ServerCtx_t * server) {
#ifdef _WIN32
  closesocket(server->sock);
  WSACleanup();
#elif __unix__
  close(server->sock);
#endif
  free(server->addr);
  server->connected = false;
}

int server_connect(ServerCtx_t * server, const char * address, char * port) {
  if (server->connected) return -2;
  int ret = 0;
#ifdef _WIN32
  // ------------------------------------------------------------------------------------------
  // initialize Winsock
  // MAKEWORD(2, 2) is a version, 
  // and wsaData will be filled with initialized library information.
  WSADATA wsaData;
  if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
    logg("[server_connect]WSAStartup() error!");
    return -1;
  }
  logg("[server_connect]WSAStartup() succeed.\n");
#endif
  // ------------------------------------------------------------------------------------------
  // create client socket
  // Protocol Family: PF_INET, PF_INET6, PF_LOCAL, PF_PACKET, PF_IPX
  // Type: SOCK_STREAM, SOCK_DGRAM

  server->addr = address_create(address, port);
  if (!server->addr) {
    return -2;
  }
  server->sock = socket(AF_INET, SOCK_STREAM, 0);
  if (server->sock == -1) {
    logg("[server_connect]Failed to get a socket\n");
    return -3;
  }
  logg("[server_connect]Socket = %lld\n", server->sock);

  ret = connect(server->sock, (SocketAddr_t*)server->addr, sizeof(SocketAddr_t));

  if (!ret) {
    server->connected = true;
    logg("[server_connect]Connected to %s:%s\n", address, port);
  } else {
    server_disconnect(server);
    logg("[server_connect]Failed to connect to %s:%s\n", address, port);
  }
  
  return ret;
}

struct monitor_args {
  Process_t minichlink;
  ServerCtx_t arduino;
  og_thread_t th_sending;
  og_thread_t th_receiving;
  bool sending;
  bool receiving;
} monitor;

void * send_thread(void * args) {
  struct monitor_args * ctx = args;
  ctx->sending = true;
  char buf[256];
  int n;
  while (true) {
    n = process_read(&ctx->minichlink, buf, sizeof(buf));
    if (!n || n < 0) break;
    send(ctx->arduino.sock, buf, n, 0);
  }
  
  logg("[send_thread]End send thread\n");
  ctx->sending = false;
  return NULL;
}

void * receive_thread(void * args) {
  struct monitor_args * ctx = args;
  ctx->receiving = true;
  char buf[256];
  int n;
  while (true) {
    n = recv(ctx->arduino.sock, buf, sizeof(buf), 0);
    if (!n || n < 0) break;
    process_write(&ctx->minichlink, buf, n);
  }
  logg("[receive_thread]End receive thread\n");
  ctx->receiving = false;
  return NULL;
}

int monitor_start(struct monitor_args * mon, char * cmd, char * addr, char * port) {
  if (process_run(&mon->minichlink, cmd) != 0) {
    logg("[monitor_start]Failed to start minichlink\n");
    return -1;
  }

  if (server_connect(&mon->arduino, addr, port)) {
    logg("[monitor_start]Failed to connect to the server\n");
    return -2;
  }

  mon->sending = true;
  // pthread_create(&mon->th_sending, NULL, &send_thread, mon);
  mon->th_sending = OGCreateThread(&send_thread, mon);
  mon->receiving = true;
  // pthread_create(&mon->th_receiving, NULL, &receive_thread, mon);
  mon->th_receiving = OGCreateThread(&receive_thread, mon);
  
  return 0;
}

void monitor_stop(struct monitor_args * mon) {
  if (mon->sending) {
    mon->sending = false;
    // pthread_cancel(mon->th_sending);
    OGCancelThread(mon->th_sending);
    process_close(&mon->minichlink);
  }
  if (mon->receiving) {
    mon->receiving = false;
    // pthread_cancel(mon->th_receiving);
    OGCancelThread(mon->th_receiving);
    server_disconnect(&mon->arduino);
  }
}

#if (WIN32)
char minichlink_path[1024] = {"./minichlink/minichlink.exe"};
#else
char minichlink_path[1024] = {"./minichlink/minichlink"};
#endif

int main(int argc, char ** argv) {
  log_client_connect("127.0.0.1", 12345);
  if (argc > 1) {
		for (int i = 1; i < argc; i++) {
			if (!strncmp(argv[i], "-m", 2)) {
        strncpy(minichlink_path, argv[++i], sizeof(minichlink_path));
			}
		}
	}
  
  logg("Using this minichlink path: %s\n", minichlink_path);
  
  int protocolv = 0;
  char buffer[256];
  char param1[128];
  char param2[128];
  char param3[128];
  while (fgets(buffer, sizeof(buffer), stdin)) {
    logg(buffer);
    if (sscanf(buffer, "HELLO %d \"%[^\"\r\n]\"", &protocolv, param1) == 2) {
			reply_hello();
		} else if (!strncmp(buffer, "DESCRIBE", 8)) {
      reply_describe_monitor("minichlink");
    } else if (!strncmp(buffer, "CONFIGURE", 9)) {
      reply_ok("configure");
    } else if (sscanf(buffer, "OPEN %127[^:]:%15s %127[^[]]", param1, param2, param3) == 3) {
      char terminal_cmd[2048];
      snprintf(terminal_cmd, sizeof(terminal_cmd), "%s -T", minichlink_path);
      for (int i = 0; i < sizeof(dev_type_list)/sizeof(device_type_t); i++) {
        if (!strncmp(dev_type_list[i].cmd, param3, strlen(dev_type_list[i].cmd))) {
          // strcat(terminal_cmd, " -T");
          snprintf(terminal_cmd, sizeof(terminal_cmd), "%s %s -T", minichlink_path, dev_type_list[i].cmd);
          break;
        }
      }
      int ret = 0;
      if (!(ret = monitor_start(&monitor, terminal_cmd, param1, param2))) {
        logg("opened\n");
        reply_ok("open");
      } else {
        logg("failed to open\n");
        char msg[64];
        sprintf(msg, "Failed to open monitor - %d", ret);
        reply_error("open", msg);
      }
    } else if (!strncmp(buffer, "CLOSE", 5)) {
      monitor_stop(&monitor);
      reply_ok("close");
    } else if (!strncmp(buffer, "QUIT", 4)) {
      monitor_stop(&monitor);
      reply_ok("quit");
      break;
    } else {
      char reply_buffer[320];
      sprintf(reply_buffer, "Unknown command: %s", buffer);
      reply_error("command_error", reply_buffer);
    }
  }
  
  // monitor_start(&monitor, "./minichlink/minichlink -T", "127.0.0.1", "12345");
  
  // while(true) {
  //   if (!monitor.sending || !monitor.receiving) {
  //     if (!monitor.sending) {
  //       pthread_cancel(monitor.th_receiving);
  //       monitor.receiving = false;
  //       break;
  //     } else {
  //       pthread_cancel(monitor.th_sending);
  //       monitor.sending = false;
  //       break;
  //     }
  //   }
  // }
  // if (pthread_join(thread1, NULL) || pthread_join(thread2, NULL)) {
  //   fprintf(stderr, "Error joining thread\n");
  //   return 1;
  // }

  logg("Thread has finished. Exiting main thread.\n");
  // printf("%d %d\n", args.receiving, args.sending);
  return 0;
}

