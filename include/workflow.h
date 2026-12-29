#ifndef CAMPUS_WORKFLOW_H
#define CAMPUS_WORKFLOW_H
#include "user.h"
#include "news.h"

bool archive_news(App *app, int id);
bool restore_news(App *app, int id);
bool reconcile(App *app);
bool edit_news(App *app, int id, const News *draft);
bool visible(const App *app, const News *n);
/* id 为 0 时新建，否则只能修改本人被驳回的稿件。 */
bool submit(App *app, int id, const News *draft);
bool review(App *app, int id, bool approve, const char *reason);
#endif
