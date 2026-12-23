#ifndef CAMPUS_COMMENT_H
#define CAMPUS_COMMENT_H
#include "user.h"
bool comments_load(App *app);
void comments_clear(App *app);
bool add_comment(App *app, int news_id, const char *text);
bool hide_comment(App *app, int news_id, int id);
#endif
