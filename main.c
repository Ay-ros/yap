/* Desktop only. yap.exe --test checks the sample, and a filename
   prints the listing. The page does not use this file. It calls
   yap_compile in compile.c. build_wasm.js leaves main.c out. */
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
  check("no syscall", !contains(json, "0000014C") && !contains(json, "SYSCALL"));
  check("yap is LD", contains(json, "\"mnemonic\":\"LD\"") && contains(json, "DC090040") && contains(json, "DC0A0048") && contains(json, "str1"));
  check("store result", contains(json, "\"mnemonic\":\"SD\"") && contains(json, "FC090040"));
  check("yap is not LB", !contains(json, "\"mnemonic\":\"LB\""));

  load_source("lockin\nyap 5 + 2 periodt\npeacout\n");
  json = yap_compile();
  check("expression yap stores then loads", contains(json, "\"ok\":true") && contains(json, "\"output\":[\"7\"]") && contains(json, "SD R3, yapval(R0)") && contains(json, "LD R3, yapval(R0)") && contains(json, "yapval: .dword"));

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
  check("wide literal", contains(json, "\"ok\":true") && contains(json, "\"output\":[\"40000\",\"-40000\",\"3000000000\"]") && contains(json, "DC010018") && contains(json, "\"name\":\"wide\",\"value\":40000"));

  load_source("npc c fr 'AB' periodt\n");
  json = yap_compile();
  check("npc length", contains(json, "\"ok\":false") && contains(json, "one character"));

  load_source("lockin\naura a fr - 5 periodt\npeacout\n");
  json = yap_compile();
  check("no unary minus", contains(json, "\"ok\":false") && contains(json, "unary minus"));

  load_source("lockin\naura sigma fr 60 periodt\naura alpha fr sigma + 7 periodt\nyap alpha periodt\nnpc fanum fr 'y' + alpha periodt\nyap \"fanum is\" + fanum periodt\npeacout\n");
  json = yap_compile();
  check("string not in plus", contains(json, "\"ok\":false") && contains(json, "direct value of yap"));

  load_source("lockin\naura str1 fr 42 periodt\nyap \"Hello\" periodt\npeacout\n");
  json = yap_compile();
  check("string label skips name", contains(json, "\"ok\":true") && contains(json, "str1: .dword") && contains(json, "str2: .asciiz \\\"Hello\\\""));

  {
    char long_src[256];
    char body[71];
    int k;
    for (k = 0; k < 70; k++) body[k] = 'a';
    body[70] = 0;
    copy_str(long_src, sizeof long_src, "lockin\nyap \"");
    {
      size_t n = 0;
      while (long_src[n]) n++;
      copy_str(long_src + n, sizeof long_src - n, body);
      n = 0;
      while (long_src[n]) n++;
      copy_str(long_src + n, sizeof long_src - n, "\" periodt\npeacout\n");
    }
    load_source(long_src);
    json = yap_compile();
    check("long string kept", contains(json, "\"ok\":true") && contains(json, body));
  }

  {
    char src[512];
    char body[160];
    int k;
    size_t n;
    for (k = 0; k < 159; k++) body[k] = 'b';
    body[159] = 0;
    copy_str(src, sizeof src, "lockin\nyap \"");
    n = 0;
    while (src[n]) n++;
    copy_str(src + n, sizeof src - n, body);
    n = 0;
    while (src[n]) n++;
    copy_str(src + n, sizeof src - n, "\" periodt\npeacout\n");
    load_source(src);
    json = yap_compile();
    check("full string printout", contains(json, "\"ok\":true") && contains(json, body));
  }

  load_source("lockin\naura abcdefghijklmnop fr 1 periodt\nyap abcdefghijklmnop periodt\npeacout\n");
  json = yap_compile();
  check("full name in label", contains(json, "\"ok\":true") && contains(json, "abcdefghijklmnop: .dword") && contains(json, "SD R1, abcdefghijklmnop(R0)") && contains(json, "LD R1, abcdefghijklmnop(R0)"));

  load_source("lockin\naura abcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcd fr 1 periodt\npeacout\n");
  json = yap_compile();
  check("name too long", contains(json, "\"ok\":false") && contains(json, "name is too long"));

  {
    char many[8192];
    int k;
    size_t n = 0;
    copy_str(many, sizeof many, "lockin\n");
    for (k = 0; k < 129; k++) {
      while (many[n]) n++;
      copy_str(many + n, sizeof many - n, "yap \"x\" periodt\n");
    }
    while (many[n]) n++;
    copy_str(many + n, sizeof many - n, "peacout\n");
    load_source(many);
    json = yap_compile();
    check("memory table full", contains(json, "\"ok\":false") && contains(json, "data image"));
  }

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
      int i;
      printf("=== PARSER ===\n");
      for (i = 0; i < run_n; i++) printf("%s\n", run_out[i]);
      printf("\n=== MIPS64 ===\n%s", listing_buf);
      printf("\n=== HEX / BINARY ===\n");
      for (i = 0; i < ncode; i++) {
        char hex[9];
        int b;
        uint32_t w = code[i].word;
        for (b = 31; b >= 0; b--) putchar((char)('0' + ((w >> b) & 1)));
        hex8(w, hex);
        printf(" | %s\n", hex);
      }
    }
  }
  return 0;
}
#endif
