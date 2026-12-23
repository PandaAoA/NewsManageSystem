#ifndef CAMPUS_TUI_H
#define CAMPUS_TUI_H
#include "query.h"

typedef enum { NORMAL, EMPHASIS, ACCENT, SUCCESS, WARNING, MUTED, DANGER } Tone;
void screen(const char *name);
void tone(Tone style);
void rule(void);
void command_line(const char *commands);
void table_header(void);
void table_news(const App *app, const News *n, const char *key, bool hot);
void highlight(const char *text, const char *key, int limit);
bool show_image(int id);
void author_chart(const App *app, const AuthorCount *rows, size_t count);
void category_chart(const Row *head);
void trend_chart(const size_t months[12]);
#endif
