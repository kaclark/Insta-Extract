#define _GNU_SOURCE
#define FIO_IO
#define FIO_HTTP
#include "vendor/fio-stl.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static pid_t job_pid;
static int job_state; /* 0 idle, 1 running, 2 done, 3 failed */

static void send_text(fio_http_s *h, int status, const char *type, const char *body) {
  fio_http_status_set(h, status);
  fio_http_response_header_set(h, FIO_STR_INFO1("content-type"),
                               (fio_str_info_s){.buf = (char *)type, .len = strlen(type)});
  fio_http_response_header_set(h, FIO_STR_INFO1("cache-control"), FIO_STR_INFO1("no-store"));
  fio_http_write(h, .buf = body, .len = strlen(body), .finish = 1);
}

static int path_is(fio_str_info_s path, const char *want) {
  return path.len == strlen(want) && !memcmp(path.buf, want, path.len);
}

static int safe_name(const char *s, int dot) {
  if (!*s || strlen(s) > 200) return 0;
  for (; *s; ++s)
    if (!isalnum((unsigned char)*s) && *s != '_' && *s != '-' && !(dot && *s == '.'))
      return 0;
  return 1;
}

static const char *media_type(const char *name) {
  const char *ext = strrchr(name, '.');
  if (!ext) return NULL;
  if (!strcasecmp(ext, ".jpg") || !strcasecmp(ext, ".jpeg") || !strcasecmp(ext, ".png") || !strcasecmp(ext, ".webp")) return "image";
  if (!strcasecmp(ext, ".mp4") || !strcasecmp(ext, ".webm")) return "video";
  return NULL;
}

static int is_poster(const char *name) {
  size_t len = strlen(name);
  const char *suffix = ".poster.jpg";
  size_t suffix_len = strlen(suffix);
  return len > suffix_len && !strcmp(name + len - suffix_len, suffix);
}

static void poll_job(void) {
  if (job_state != 1) return;
  int status;
  pid_t result = waitpid(job_pid, &status, WNOHANG);
  if (result == job_pid) job_state = WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 2 : 3;
  else if (result < 0) job_state = 3;
}

static void list_media(fio_http_s *h) {
  char *json = NULL;
  size_t size = 0;
  FILE *out = open_memstream(&json, &size);
  if (!out) { send_text(h, 500, "text/plain", "Could not list media"); return; }
  fputs("[", out);
  int first = 1;
  struct dirent **posts = NULL;
  int post_count = scandir("downloads", &posts, NULL, alphasort);
  for (int i = 0; i < post_count; ++i) {
    const char *post = posts[i]->d_name;
    if (!safe_name(post, 0)) { free(posts[i]); continue; }
    char dir[512];
    snprintf(dir, sizeof dir, "downloads/%s", post);
    struct stat st;
    if (stat(dir, &st) || !S_ISDIR(st.st_mode)) { free(posts[i]); continue; }
    struct dirent **files = NULL;
    int count = scandir(dir, &files, NULL, alphasort);
    for (int j = 0; j < count; ++j) {
      const char *name = files[j]->d_name;
      const char *type = safe_name(name, 1) && !is_poster(name) ? media_type(name) : NULL;
      if (type) {
        char path[768];
        snprintf(path, sizeof path, "%s/%s", dir, name);
        if (!stat(path, &st) && S_ISREG(st.st_mode)) {
          int has_poster = 0;
          if (!strcmp(type, "video")) {
            char poster_path[800];
            snprintf(poster_path, sizeof poster_path, "%s.poster.jpg", path);
            has_poster = !stat(poster_path, &st) && S_ISREG(st.st_mode);
          }
          fprintf(out, "%s{\"post\":\"%s\",\"file\":\"%s\",\"type\":\"%s\",\"poster\":%s}",
                  first ? "" : ",", post, name, type, has_poster ? "true" : "false");
          first = 0;
        }
      }
      free(files[j]);
    }
    free(files);
    free(posts[i]);
  }
  free(posts);
  fputs("]", out);
  fclose(out);
  fio_http_response_header_set(h, FIO_STR_INFO1("content-type"), FIO_STR_INFO1("application/json"));
  fio_http_response_header_set(h, FIO_STR_INFO1("cache-control"), FIO_STR_INFO1("no-store"));
  fio_http_write(h, .buf = json, .len = size, .dealloc = free, .finish = 1);
}

static void serve_media(fio_http_s *h, fio_str_info_s path) {
  if (path.len >= 480) { send_text(h, 404, "text/plain", "Not found"); return; }
  char rel[480];
  rel[0] = '/';
  memcpy(rel + 1, path.buf + 7, path.len - 7);
  rel[path.len - 6] = 0;
  char *slash = strchr(rel + 1, '/');
  if (!slash || strchr(slash + 1, '/')) { send_text(h, 404, "text/plain", "Not found"); return; }
  *slash = 0;
  if (!safe_name(rel + 1, 0) || !safe_name(slash + 1, 1) || !media_type(slash + 1)) {
    send_text(h, 404, "text/plain", "Not found"); return;
  }
  *slash = '/';
  if (fio_http_static_file_response(h, FIO_STR_INFO1("downloads"),
                                    (fio_str_info_s){.buf = rel, .len = strlen(rel)}, 60))
    send_text(h, 404, "text/plain", "Not found");
}

static void start_job(fio_http_s *h) {
  poll_job();
  if (job_state == 1) { send_text(h, 409, "application/json", "{\"error\":\"A download is already running\"}"); return; }
  fio_str_info_s marker = fio_http_request_header(h, FIO_STR_INFO1("x-requested-with"), 0);
  if (!path_is(marker, "Insta-Extract")) { send_text(h, 403, "application/json", "{\"error\":\"Request blocked\"}"); return; }
  size_t len = fio_http_body_length(h);
  if (!len || len > 4096) { send_text(h, 400, "application/json", "{\"error\":\"Paste 1 to 8 links (max 4 KB)\"}"); return; }
  fio_str_info_s body = fio_http_body_read(h, len);
  char *text = malloc(body.len + 1);
  if (!text) { send_text(h, 500, "application/json", "{\"error\":\"Out of memory\"}"); return; }
  memcpy(text, body.buf, body.len);
  text[body.len] = 0;
  if (!strstr(text, "instagram.com/")) { free(text); send_text(h, 400, "application/json", "{\"error\":\"No Instagram link found\"}"); return; }

  char *argv[] = {"python3", "download.py", "-o", "downloads", "--text", text, NULL};
  int error = posix_spawnp(&job_pid, "python3", NULL, NULL, argv, environ);
  free(text);
  if (error) { send_text(h, 500, "application/json", "{\"error\":\"Could not start downloader\"}"); return; }
  job_state = 1;
  send_text(h, 202, "application/json", "{\"running\":true}");
}

static void on_http(fio_http_s *h) {
  fio_str_info_s path = fio_http_path(h);
  if (fio_http_method_is_get(h) && path_is(path, "/")) {
    if (fio_http_static_file_response(h, FIO_STR_INFO1("web"), FIO_STR_INFO1("/index.html"), 0))
      send_text(h, 500, "text/plain", "Gallery unavailable");
  } else if (fio_http_method_is_get(h) &&
             (path_is(path, "/manifest.webmanifest") || path_is(path, "/sw.js") ||
              path_is(path, "/icons/icon-192.png") || path_is(path, "/icons/icon-512.png"))) {
    if (path_is(path, "/manifest.webmanifest"))
      fio_http_response_header_set(h, FIO_STR_INFO1("content-type"), FIO_STR_INFO1("application/manifest+json"));
    if (path_is(path, "/sw.js"))
      fio_http_response_header_set(h, FIO_STR_INFO1("cache-control"), FIO_STR_INFO1("no-cache"));
    if (fio_http_static_file_response(h, FIO_STR_INFO1("web"), path, 0))
      send_text(h, 404, "text/plain", "Not found");
  } else if (fio_http_method_is_get(h) && path_is(path, "/api/media")) {
    list_media(h);
  } else if (fio_http_method_is_get(h) && path_is(path, "/api/status")) {
    poll_job();
    const char *body = job_state == 1 ? "{\"state\":\"running\"}" :
                       job_state == 2 ? "{\"state\":\"done\"}" :
                       job_state == 3 ? "{\"state\":\"failed\"}" : "{\"state\":\"idle\"}";
    send_text(h, 200, "application/json", body);
  } else if (fio_http_method_is_post(h) && path_is(path, "/api/extract")) {
    start_job(h);
  } else if (fio_http_method_is_get(h) && path.len > 7 && !memcmp(path.buf, "/media/", 7)) {
    serve_media(h, path);
  } else {
    send_text(h, 404, "text/plain", "Not found");
  }
}

int main(void) {
  const char *address = getenv("LISTEN_ADDR");
  if (!address) address = "127.0.0.1:3000";
  if (!fio_http_listen(address, .on_http = on_http, .max_body_size = 4096, .log = 1)) {
    fprintf(stderr, "Could not listen on %s\n", address);
    return 1;
  }
  fprintf(stderr, "Listening on http://%s\n", address);
  fio_io_start(0);
  return 0;
}
