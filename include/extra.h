#ifndef CAMPUS_EXTRA_H
#define CAMPUS_EXTRA_H
#include "user.h"

/* 扩展表使用新闻编号做关联键，归档和恢复都不需要改变关联关系。 */
typedef enum { READS=1, STAR, PIN, MESSAGE } Kind;
typedef struct Extra {
    Kind kind;
    int news_id, user_id, value;
    char text[512];
    struct Extra *next;
} Extra;
bool extras_load(App *app);
void extras_clear(App *app);
bool record_read(App *app, int id);
bool starred(const App *app, int id);
bool toggle_star(App *app, int id);
bool set_pin(App *app, int id, const char *until);
const char *pin_date(const App *app, int id);
bool pinned(const App *app, int id);
size_t score(const App *app, int id);
int reads(const App *app, int id);
void notify_author(App *app, const News *n, const char *action);
int unread(const App *app);
bool mark_read(App *app);
bool restore_news(App *app, int id);
#endif
