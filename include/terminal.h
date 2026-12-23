#ifndef CAMPUS_TERMINAL_H
#define CAMPUS_TERMINAL_H
#include "query.h"
bool ui_start(void);
void ui_stop(void);
bool ui_active(void);
bool ui_color(void);
int ui_width(void);
void ui_reset(void);
void ui_style(int style);
void ui_text(const char *s);
void ui_bytes(const char *s, int n);
void ui_line(const char *s);
void ui_char(int c);
void ui_print(const char *format, ...) __attribute__((format(printf,1,2)));
bool ui_picture(const unsigned char *rgb, int w, int h, int cols, int rows);
void ui_pixel(int r, int g, int b);
bool ui_prompt(const char *prompt, char *buf, size_t cap, bool hidden);
bool ui_home(const App *app, View view, const char *title, const NewsFilter *filter,
             Settings order, size_t *page, char cmd[32]);
#endif
