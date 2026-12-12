/* kbd.c - the version with keyboard (make WITH_KBD=1): the CEC Keyboard built into this app. The Dock stops an app's tick while a keyboard
   package is open; built in, receiving and a running transmission go on while the operator types. The same source as apps/engkbd. */
#define KBD_EMBED
#define KBD_DATA 4096u                         /* behind this app's settings and phrases */
#include "../engkbd/main.c"
