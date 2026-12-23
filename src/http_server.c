#include "http_server.h"
#include "app.h"
#include "app_config.h"
#include "dashboard_html.h"

#include "lwip/api.h"
#include "lwip/netbuf.h"
#include "lwip/pbuf.h"
#include "lwip/ip_addr.h"

#include "FreeRTOS.h"
#include "task.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static char status_json[768];
static char tasks_json[2048];

static int send_all(struct netconn *conn, const char *data, size_t len)
{
  while (len > 0U) {
    size_t chunk = (len > 1024U) ? 1024U : len;
    if (netconn_write(conn, data, chunk, NETCONN_COPY) != ERR_OK) {
      return -1;
    }
    data += chunk;
    len -= chunk;
  }
  return 0;
}

static void send_headers(struct netconn *conn, const char *status,
                         const char *content_type, size_t content_length)
{
  char header[192];
  int n = snprintf(header, sizeof(header),
                   "HTTP/1.1 %s\r\n"
                   "Content-Type: %s\r\n"
                   "Content-Length: %u\r\n"
                   "Cache-Control: no-store\r\n"
                   "Connection: close\r\n\r\n",
                   status, content_type, (unsigned)content_length);
  if (n > 0) {
    send_all(conn, header, (size_t)n);
  }
}

static void send_body(struct netconn *conn, const char *status,
                      const char *content_type, const char *body, size_t len)
{
  send_headers(conn, status, content_type, len);
  send_all(conn, body, len);
}

static void send_204(struct netconn *conn)
{
  static const char resp[] = "HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n";
  send_all(conn, resp, sizeof(resp) - 1U);
}

static void handle_client(struct netconn *client)
{
  struct netbuf *inbuf = NULL;

  if (netconn_recv(client, &inbuf) != ERR_OK || inbuf == NULL) {
    return;
  }

  char req[256];
  size_t req_len = 0;

  void *data = NULL;
  u16_t len = 0;
  if (netbuf_data(inbuf, &data, &len) == ERR_OK && data != NULL) {
    req_len = (len < (sizeof(req) - 1U)) ? (size_t)len : (sizeof(req) - 1U);
    memcpy(req, data, req_len);
    req[req_len] = '\0';
  }
  netbuf_delete(inbuf);

  char method[8] = {0};
  char path[128] = {0};
  if (sscanf(req, "%7s %127s", method, path) != 2) {
    return;
  }

  char *query = strchr(path, '?');
  if (query != NULL) {
    *query++ = '\0';
  }

  app_requests_inc();

  if (strcmp(method, "GET") != 0) {
    send_body(client, "405 Method Not Allowed", "application/json",
              "{\"error\":\"method not allowed\"}", 30);
    return;
  }

  if (strcmp(path, "/api/status") == 0) {
    size_t n = app_build_status_json(status_json, sizeof(status_json));
    send_body(client, "200 OK", "application/json", status_json, n);
  } else if (strcmp(path, "/api/tasks") == 0) {
    size_t n = app_build_tasks_json(tasks_json, sizeof(tasks_json));
    send_body(client, "200 OK", "application/json", tasks_json, n);
  } else if (strcmp(path, "/api/led") == 0) {
    int brightness = app_led_get_brightness();
    if (query != NULL) {
      const char *p = strstr(query, "b=");
      if (p != NULL) {
        brightness = atoi(p + 2);
      } else if (strstr(query, "on=1") != NULL) {
        brightness = 100;
      } else if (strstr(query, "on=0") != NULL) {
        brightness = 0;
      }
    }
    app_led_set_brightness(brightness);

    char json[64];
    int n = snprintf(json, sizeof(json), "{\"ok\":true,\"brightness\":%d}",
                     app_led_get_brightness());
    if (n > 0) {
      send_body(client, "200 OK", "application/json", json, (size_t)n);
    }
  } else if (strcmp(path, "/favicon.ico") == 0) {
    send_204(client);
  } else if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0) {
    send_body(client, "200 OK", "text/html; charset=utf-8",
              (const char *)dashboard_html, dashboard_html_len);
  } else {
    static const char not_found[] = "{\"error\":\"not found\"}";
    send_body(client, "404 Not Found", "application/json",
              not_found, sizeof(not_found) - 1U);
  }
}

void http_server_task(void *argument)
{
  (void)argument;

  struct netconn *conn = netconn_new(NETCONN_TCP);
  if (conn == NULL) {
    vTaskDelete(NULL);
    return;
  }

  if (netconn_bind(conn, IP_ADDR_ANY, APP_HTTP_PORT) != ERR_OK) {
    netconn_delete(conn);
    vTaskDelete(NULL);
    return;
  }

  if (netconn_listen(conn) != ERR_OK) {
    netconn_delete(conn);
    vTaskDelete(NULL);
    return;
  }

  for (;;) {
    struct netconn *client = NULL;
    if (netconn_accept(conn, &client) == ERR_OK && client != NULL) {
      handle_client(client);
      netconn_close(client);
      netconn_delete(client);
    }
  }
}
