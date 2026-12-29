/* vinput: move the pointer and press keys on KWin's virtual screen (test tool, not part of Lin09).
   Commands come from the arguments: move X Y | press B | release B | click [B] | dbl | wheel N | key a+b | type TEXT | sleep MS | touch X Y */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <linux/input-event-codes.h>
#include <wayland-client.h>
#include "fake-input-client.h"
static struct org_kde_kwin_fake_input *fi; static struct wl_display *d;
static void add(void *u, struct wl_registry *r, uint32_t n, const char *i, uint32_t v) {
	if (!strcmp(i, org_kde_kwin_fake_input_interface.name)) fi = wl_registry_bind(r, n, &org_kde_kwin_fake_input_interface, v < 5 ? v : 5); }
static void rem(void *u, struct wl_registry *r, uint32_t n) {}
static const struct wl_registry_listener L = {add, rem};
static void ms(int n) { wl_display_roundtrip(d); usleep(n * 1000); }
static void btn(int b, int s) { org_kde_kwin_fake_input_button(fi, b, s); ms(15); }
static void key(int k, int s) { org_kde_kwin_fake_input_keyboard_key(fi, k, s); ms(6); }
static const char *names[] = {"esc","1","2","3","4","5","6","7","8","9","0","minus","equal","backspace","tab","q","w","e","r","t","y","u","i","o","p","bracketleft","bracketright","enter","ctrl","a","s","d","f","g","h","j","k","l","semicolon","apostrophe","grave","shift","backslash","z","x","c","v","b","n","m","comma","period","slash","rshift","kpstar","alt","space","caps","f1","f2","f3","f4","f5","f6","f7","f8","f9","f10",0};
static int code(const char *s) {
	for (int i = 0; names[i]; i++) if (!strcasecmp(names[i], s)) return i + 1;
	struct { const char *n; int c; } t[] = {{"f11",87},{"f12",88},{"super",125},{"meta",125},{"up",103},{"down",108},{"left",105},{"right",106},{"home",102},{"end",107},{"pgup",104},{"pgdn",109},{"insert",110},{"delete",111},{"print",99},{"pause",119},{"menu",127},{"altgr",100}};
	for (size_t i = 0; i < sizeof t / sizeof *t; i++) if (!strcasecmp(t[i].n, s)) return t[i].c;
	fprintf(stderr, "no key %s\n", s); return 0; }
static void chr(char c) {
	const char *plain = "`1234567890-=[]\\;',./ \n\t", *up = "~!@#$%^&*()_+{}|:\"<>?";
	int k[] = {41,2,3,4,5,6,7,8,9,10,11,12,13,26,27,43,39,40,51,52,53,57,28,15};
	int sh = 0, kc = 0; const char *p;
	if (isalpha(c)) { char b[2] = {tolower(c), 0}; kc = code(b); sh = isupper(c); }
	else if ((p = strchr(plain, c))) kc = k[p - plain];
	else if ((p = strchr(up, c))) { kc = k[p - up]; sh = 1; }
	if (sh) key(42, 1); key(kc, 1); key(kc, 0); if (sh) key(42, 0); }
int main(int n, char **a) {
	d = wl_display_connect(0); if (!d) return fprintf(stderr, "no display\n"), 1;
	struct wl_registry *r = wl_display_get_registry(d); wl_registry_add_listener(r, &L, 0); wl_display_roundtrip(d);
	if (!fi) return fprintf(stderr, "no fake input\n"), 1;
	org_kde_kwin_fake_input_authenticate(fi, "vinput", "test"); wl_display_roundtrip(d);
	static double x, y;
	for (int i = 1; i < n; i++) {
		char *c = a[i];
#define A(k) (i + k < n ? a[i + k] : "0")
		if (strstr("click rclick mclick dbl", c) && i + 2 < n && isdigit(a[i + 1][0])) { // click X Y
			x = atof(A(1)); y = atof(A(2)); i += 2; org_kde_kwin_fake_input_pointer_motion_absolute(fi, wl_fixed_from_double(x), wl_fixed_from_double(y)); ms(40); }
		if (!strcmp(c, "move")) { x = atof(A(1)); y = atof(A(2)); i += 2; org_kde_kwin_fake_input_pointer_motion_absolute(fi, wl_fixed_from_double(x), wl_fixed_from_double(y)); ms(12); }
		else if (!strcmp(c, "glide")) { double x0 = x, y0 = y, x1 = atof(A(1)), y1 = atof(A(2)); int st = atoi(A(3)); i += 3; for (int j = 1; j <= st; j++) { x = x0 + (x1 - x0) * j / st; y = y0 + (y1 - y0) * j / st; org_kde_kwin_fake_input_pointer_motion_absolute(fi, wl_fixed_from_double(x), wl_fixed_from_double(y)); ms(12); } }
		else if (!strcmp(c, "press")) { btn(atoi(A(1)) == 3 ? BTN_RIGHT : BTN_LEFT, 1); i++; }
		else if (!strcmp(c, "release")) { btn(atoi(A(1)) == 3 ? BTN_RIGHT : BTN_LEFT, 0); i++; }
		else if (!strcmp(c, "drag")) { x = atof(A(1)); y = atof(A(2)); org_kde_kwin_fake_input_pointer_motion_absolute(fi, wl_fixed_from_double(x), wl_fixed_from_double(y)); ms(30); btn(BTN_LEFT, 1);
			double x0 = x, y0 = y, x1 = atof(A(3)), y1 = atof(A(4)); i += 4; for (int j = 1; j <= 10; j++) { x = x0 + (x1 - x0) * j / 10; y = y0 + (y1 - y0) * j / 10; org_kde_kwin_fake_input_pointer_motion_absolute(fi, wl_fixed_from_double(x), wl_fixed_from_double(y)); ms(14); } ms(40); btn(BTN_LEFT, 0); ms(60); }
		else if (!strcmp(c, "click")) { btn(BTN_LEFT, 1); btn(BTN_LEFT, 0); }
		else if (!strcmp(c, "rclick")) { btn(BTN_RIGHT, 1); btn(BTN_RIGHT, 0); }
		else if (!strcmp(c, "mclick")) { btn(BTN_MIDDLE, 1); btn(BTN_MIDDLE, 0); }
		else if (!strcmp(c, "dbl")) { btn(BTN_LEFT, 1); btn(BTN_LEFT, 0); btn(BTN_LEFT, 1); btn(BTN_LEFT, 0); }
		else if (!strcmp(c, "wheel")) { org_kde_kwin_fake_input_axis(fi, 0, wl_fixed_from_int(15 * atoi(A(1)))); ms(20); i++; }
		else if (!strcmp(c, "touch")) { org_kde_kwin_fake_input_touch_down(fi, 0, wl_fixed_from_double(atof(A(1))), wl_fixed_from_double(atof(A(2)))); org_kde_kwin_fake_input_touch_frame(fi); ms(60); org_kde_kwin_fake_input_touch_up(fi, 0); org_kde_kwin_fake_input_touch_frame(fi); ms(20); i += 2; }
		else if (!strcmp(c, "key")) { char b[99]; int k[8], m = 0; strncpy(b, A(1), 98); for (char *s = strtok(b, "+"); s; s = strtok(0, "+")) k[m++] = code(s); for (int j = 0; j < m; j++) key(k[j], 1); ms(20); for (int j = m; j--;) key(k[j], 0); i++; }
		else if (!strcmp(c, "keydown")) { key(code(A(1)), 1); i++; } else if (!strcmp(c, "keyup")) { key(code(A(1)), 0); i++; }
		else if (!strcmp(c, "type")) { for (char *s = A(1); *s; s++) chr(*s); i++; }
		else if (!strcmp(c, "sleep")) { ms(atoi(A(1))); i++; }
		else return fprintf(stderr, "what is %s?\n", c), 1;
	}
	wl_display_roundtrip(d); return 0; }
