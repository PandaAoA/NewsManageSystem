#include "extra.h"
#include "storage.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <errno.h>
#include <time.h>

/* 按类型、新闻和用户查找记录 */
static Extra *lookup(const App *app, Kind kind, int id, int user)
{
    for (Extra *e = app->extras; e; e = e->next)
        if (e->kind == kind && e->news_id == id && e->user_id == user) return e;
    return NULL;
}

/* 保存阅读量、收藏、置顶和消息 */
static bool write_all(FILE *out, const void *data)
{
    for (const Extra *e = data; e; e = e->next)
        if (fprintf(out, "%d\t%d\t%d\t%d\t%s\n", (int)e->kind, e->news_id,
                    e->user_id, (e->kind == MESSAGE && e->value == 2) ? 0 : e->value, e->text) < 0) return false;
    return true;
}

/* 新增或更新一条扩展记录 */
static bool put(App *app, Kind kind, int id, int uid, int value, const char *text)
{
    // 每条通知都要保留，阅读量等记录可以直接更新
    Extra *old = kind == MESSAGE ? NULL : lookup(app, kind, id, uid);
    Extra *e = old ? old : calloc(1, sizeof *e);
    if (!e) return false;
    Extra backup = *e;
    *e = (Extra){kind, id, uid, value, "", old ? old->next : app->extras};
    snprintf(e->text, sizeof e->text, "%s", text);
    Extra *head = old ? app->extras : e;
    if (!save_file("extras.txt", write_all, head)) {
        if (old) *old = backup;
        else free(e);
        return false;
    }
    app->extras = head;
    return true;
}

/* 读取扩展记录 */
bool extras_load(App *app)
{
    FILE *in = fopen("extras.txt", "rb");
    if (!in) return errno == ENOENT;
    Extra **tail = &app->extras;
    char line[600];
    bool ok = true;
    while (ok && fgets(line, sizeof line, in)) {
        if (!strchr(line, '\n')) { ok = false; break; }
        line[strcspn(line, "\n")] = 0;
        // 前四列是数字，剩余部分是消息或置顶日期
        int v[4];
        char *s = line;
        for (int i = 0; i < 4; ++i) {
            char *tab = strchr(s, '\t');
            if (!tab) { ok = false; break; }
            *tab = 0;
            v[i] = number(s);
            s = tab + 1;
        }
        if (!ok || v[0] < READS || v[0] > MESSAGE || v[1] <= 0 || v[2] < 0 ||
            v[3] < 0 || (v[0] != READS && v[3] > 1) || strlen(s) >= sizeof ((Extra *)0)->text ||
            (v[0] == PIN && *s && !valid_date(s, false))) { ok = false; break; }
        for (char *p = s; *p; ++p) if ((unsigned char)*p < 32) ok = false;
        if (!ok) break;
        Extra *e = calloc(1, sizeof *e);
        if (!e) { ok = false; break; }
        *e = (Extra){(Kind)v[0], v[1], v[2], v[3], "", NULL};
        strcpy(e->text, s);
        *tail = e;
        tail = &e->next;
    }
    if (ferror(in)) ok = false;
    if (fclose(in)) ok = false;
    if (!ok) fprintf(stderr, "extras.txt 加载失败。\n");
    return ok;
}

/* 释放扩展记录链表 */
void extras_clear(App *app)
{
    while (app->extras) {
        Extra *e = app->extras;
        app->extras = e->next;
        free(e);
    }
}

/* 判断新闻是否已经公开 */
static bool published(const App *app, int id)
{
    const News *n = news_find(&app->news, id);
    return n && n->status == PUBLISHED;
}

/* 查询新闻阅读次数 */
int reads(const App *app, int id)
{
    const Extra *e = lookup(app, READS, id, 0);
    return e ? e->value : 0;
}

/* 阅读次数加一 */
bool record_read(App *app, int id)
{
    int count = reads(app, id);
    return published(app, id) && count < INT_MAX && put(app, READS, id, 0, count+1, "");
}

/* 判断当前用户是否已收藏 */
bool starred(const App *app, int id)
{
    const Extra *e = app->current ? lookup(app, STAR, id, app->current->id) : NULL;
    return e && e->value;
}

/* 收藏新闻或取消收藏 */
bool toggle_star(App *app, int id)
{
    return app->current && published(app, id) &&
        put(app, STAR, id, app->current->id, !starred(app, id), "");
}

/* 设置或取消置顶 */
bool set_pin(App *app, int id, const char *until)
{
    return is_admin(app) && published(app, id) && (!until || !*until || valid_date(until, false))
        && put(app, PIN, id, 0, until != NULL, until ? until : "");
}

/* 查询置顶截止日期 */
const char *pin_date(const App *app, int id)
{
    const Extra *e = lookup(app, PIN, id, 0);
    return e && e->value ? e->text : NULL;
}

/* 判断置顶是否仍然有效 */
bool pinned(const App *app, int id)
{
    const char *until = pin_date(app, id);
    if (!until || !*until) return until != NULL;
    char today[11];
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    return t && strftime(today, sizeof today, "%Y-%m-%d", t) && strcmp(today, until) <= 0;
}

/* 计算新闻热度 */
size_t score(const App *app, int id)
{
    // 阅读计 1 分，可见评论计 3 分，收藏计 5 分
    size_t total = reads(app, id);
    for (const Comment *c = app->comments; c; c = c->next)
        if (c->news_id == id && !c->hidden) total += 3;
    for (const Extra *e = app->extras; e; e = e->next)
        if (e->kind == STAR && e->news_id == id && e->value) total += 5;
    return total;
}

/* 给新闻作者发送消息 */
void notify_author(App *app, const News *n, const char *action)
{
    if (!app->current || n->author_id == app->current->id) return;
    char message[512];
    snprintf(message, sizeof message, "%s %s《%s》", app->current->name, action, n->title);
    if (!put(app, MESSAGE, n->id, n->author_id, 1, message))
        fprintf(stderr, "操作已保存，但通知写入失败。\n");
}

/* 统计当前用户的未读消息 */
int unread(const App *app)
{
    int total = 0;
    for (const Extra *e = app->extras; app->current && e; e = e->next)
        if (e->kind == MESSAGE && e->user_id == app->current->id && e->value) ++total;
    return total;
}

/* 将当前用户的消息标为已读 */
bool mark_read(App *app)
{
    if (!app->current) return false;
    /* 用 2 标记本次读过的消息，保存时改成 0 */
    for (Extra *e = app->extras; e; e = e->next)
        if (e->kind == MESSAGE && e->user_id == app->current->id && e->value) e->value = 2;
    bool ok = save_file("extras.txt", write_all, app->extras);
    for (Extra *e = app->extras; e; e = e->next)
        if (e->kind == MESSAGE && e->value == 2) e->value = ok ? 0 : 1;
    return ok;
}
