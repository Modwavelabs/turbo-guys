/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
#include "plat.h"
#define APP_NAME "TURBO GUYS"
#define APP_SPLASH_RGB RGB(224,52,40)
#define APP_BLOCK 256u
#define APP_CANVAS_PX (240u * 48u)
#define APP_BIG_FONT FONT_M
#define APP_SPLASH
#define APP_BATTERY_RAW
#define APP_BACKLIGHT
#define APP_HOST_EXPECT
#define APP_HOST_CMD
#define APP_HOST_REBOOT
enum { OBJ_PANEL, OBJ_REV, OBJ_NOBJ };
#define APP_STORE_MAP {0xDC000u,0xD8000u}
void app_init(void);
void app_render(int32_t *lr,uint32_t n,uint32_t gain);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a,const char *b);
int app_expect(const char *w,int *got);
int app_host_cmd(const char *cmd,const char *a,const char *b,const char *c,const char *d);
void app_host_reboot(void);

void app_splash(void);
