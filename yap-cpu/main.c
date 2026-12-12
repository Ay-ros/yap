/* Command-line driver and the self-test. */
#include "yap.h"

#ifndef YAP_FREESTANDING
static int g_failures;

static void check(const char *name, int cond) {
  if (!cond) {
    printf("FAIL %s\n", name);
    g_failures++;
  }
}

static int contains(const char *hay, const char *needle) {
  size_t n = strlen(needle);
  size_t i;
  if (!needle[0]) return 1;
  for (i = 0; hay[i]; i++) {
    size_t k = 0;
    while (needle[k] && hay[i + k] == needle[k]) k++;
    if (k == n) return 1;
  }
  return 0;
}

static void load_source(const char *s) {
  copy_str(input_buf, sizeof input_buf, s);
}

static void test_all(void) {
  const char *book =
      "lockin\n// a = 15, b = 3, c = 4, d = 2\n"
      "aura a fr 15 periodt\naura b fr 3 periodt\naura c fr 4 periodt\naura d fr 2 periodt\n"
      "aura sum fr a + b periodt\naura product fr sum * c periodt\n"
      "aura difference fr product - d periodt\naura quotient fr difference / b periodt\n"
      "aura result fr quotient + a * d periodt\n"
      "yap result periodt\nyap \"bussin\" periodt\npeacout\n";
  const char *json;
  const char *hexes[] = {"6401000F", "64020003", "64030004", "64040002", "0022282D", "00A3309C", "00C4382F", "00E2409E", "0024509C", "010A482D"};
  int i;
  load_source(book);
  json = yap_compile();
  check("sample 53 ok", contains(json, "\"ok\":true"));
  for (i = 0; i < 10; i++) check(hexes[i], contains(json, hexes[i]));
  check("result 53", contains(json, "\"name\":\"result\",\"value\":53"));
  check("printed", contains(json, "\"output\":[\"53\",\"bussin\"]"));

  load_source("lockin\naura a fr 2 periodt\naura b fr 3 periodt\naura c fr 4 periodt\naura x fr a + b * c periodt\naura y fr (a + b) * c periodt\npeacout\n");
  json = yap_compile();
  check("precedence", contains(json, "\"name\":\"x\",\"value\":14") && contains(json, "\"name\":\"y\",\"value\":20"));

  load_source("lockin\naura a fr 1 periodt\naura b fr 0 periodt\naura c fr a / b periodt\npeacout\n");
  json = yap_compile();
  check("div zero", contains(json, "\"ok\":true") && contains(json, "division by zero"));

  load_source("lockin\naura a fr 1\npeacout\n");
  json = yap_compile();
  check("missing periodt", contains(json, "\"ok\":false") && contains(json, "expected periodt"));

  load_source("lockin\naura a fr 1;\npeacout\n");
  json = yap_compile();
  check("semicolon", contains(json, "\"ok\":false") && contains(json, "periodt, not a semicolon"));

  load_source("lockin\nnpc initial fr 'A' periodt\nnpc next fr 'A' + 1 periodt\naura code fr initial periodt\nyap initial periodt\nyap next periodt\nyap code periodt\npeacout\n");
  json = yap_compile();
  check("npc print", contains(json, "\"ok\":true") && contains(json, "\"output\":[\"A\",\"B\",\"65\"]"));

  load_source("lockin\naura wide fr 40000 periodt\nyap wide periodt\naura neg fr 0 - 40000 periodt\nyap neg periodt\naura big fr 3000000000 periodt\nyap big periodt\npeacout\n");
  json = yap_compile();
  check("wide literal", contains(json, "\"ok\":true") && contains(json, "\"output\":[\"40000\",\"-40000\",\"3000000000\"]") && contains(json, "DC011038") && contains(json, "\"name\":\"wide\",\"value\":40000"));

  load_source("npc c fr 'AB' periodt\n");
  json = yap_compile();
  check("npc length", contains(json, "\"ok\":false") && contains(json, "one character"));

  if (g_failures) {
    printf("%d checks failed\n", g_failures);
  } else {
    printf("YAP self-test passed\n");
  }
}

int main(int argc, char **argv) {
  if (argc > 1 && eq(argv[1], "--test")) {
    test_all();
    if (g_failures) return 1;
    return 0;
  }
  if (argc < 2) {
    printf("YAP compiler (C)\n  yap.exe --test\n  yap.exe program.yap\n");
    return 1;
  }
  {
    FILE *f = fopen(argv[1], "rb");
    size_t n;
    char *json;
    if (!f) {
      printf("could not open %s\n", argv[1]);
      return 1;
    }
    n = fread(input_buf, 1, sizeof input_buf - 1, f);
    input_buf[n] = 0;
    fclose(f);
    json = yap_compile();
    if (argc > 2 && eq(argv[2], "--json")) {
      fputs(json, stdout);
      fputc('\n', stdout);
      if (contains(json, "\"ok\":true")) return 0;
      return 1;
    }
    if (!contains(json, "\"ok\":true")) {
      printf("%s\n", json);
      return 1;
    }
    {
      const char *p = strstr(json, "\"assembly\":");
      if (p) {
        p = strchr(p, '"');
        p = strchr(p + 1, '"');
        p++;
        while (*p && *p != '"') {
          if (*p == '\\' && p[1] == 'n') {
            putchar('\n');
            p += 2;
          } else if (*p == '\\' && p[1]) {
            putchar(p[1]);
            p += 2;
          } else {
            putchar(*p);
            p++;
          }
        }
        putchar('\n');
      }
    }
  }
  return 0;
}
#endif
