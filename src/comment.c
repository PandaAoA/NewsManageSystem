#include "extra.h"
#include "comment.h"
#include "storage.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* 检查评论是否为空或含控制字符 */
static bool valid_comment(const char *text)
{
    if (!text[strspn(text, " ")] || strlen(text) >= sizeof(((Comment *)0)->text)) return false;
    for (; *text; ++text)
        if ((unsigned char)*text < 32 || *text == 127) return false;
    return true;
}

/* 把评论逐条写入文件 */
static bool write_comments(FILE *out, const void *data)
{
    for (const Comment *p = data; p; p = p->next)
        if (fprintf(out, "%d\t%d\t%d\t%s\t%d\t%s\n", p->id, p->news_id,
                    p->author_id, p->created, p->hidden, p->text) < 0) return false;
    return true;
}

/* 给已发布的新闻添加评论 */
bool add_comment(App *app, int news_id, const char *text)
{
    const News *n = news_find(&app->news, news_id);
    if (!app->current || !n || n->status != PUBLISHED || !valid_comment(text)) return false;
    /* 最新评论放在表头 */
    if (app->comments && app->comments->id == INT_MAX) return false;
    Comment *c = calloc(1, sizeof *c);
    if (!c) return false;
    c->id = app->comments ? app->comments->id + 1 : 1;
    c->author_id = app->current->id;
    c->news_id = news_id;
    strcpy(c->text, text);
    c->next = app->comments;
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    if (!local || !strftime(c->created, sizeof c->created, "%Y-%m-%d %H:%M:%S", local)
        || !save_file("comments.txt", write_comments, c)) {
        free(c);
        return false;
    }
    // 保存成功后才把新评论设为表头
    app->comments = c;
    notify_author(app, n, "评论了");
    return true;
}

/* 隐藏指定新闻下的一条评论 */
bool hide_comment(App *app, int news_id, int id)
{
    if (!is_admin(app) || !news_find(&app->news, news_id)) return false;
    for (Comment *p = app->comments; p; p = p->next) {
        if (p->id != id || p->news_id != news_id || p->hidden) continue;
        p->hidden = true;
        if (save_file("comments.txt", write_comments, app->comments)) return true;
        p->hidden = false;
        return false;
    }
    return false;
}

/* 释放评论链表 */
void comments_clear(App *app)
{
    while (app->comments) {
        Comment *c = app->comments;
        app->comments = c->next;
        free(c);
    }
}

/* 把一行记录读成一条评论 */
static bool parse_comment(char *line, Comment *c)
{
    char *f[6] = {line};
    for (int i = 1; i < 6; ++i) {
        char *tab = strchr(f[i-1], '\t');
        if (!tab) return false;
        *tab = '\0';
        f[i] = tab + 1;
    }
    c->id = number(f[0]);
    c->news_id = number(f[1]);
    c->author_id = number(f[2]);
    if (c->id <= 0 || c->news_id <= 0 || c->author_id <= 0 ||
        !valid_date(f[3], true) || (strcmp(f[4], "0") && strcmp(f[4], "1"))
        || !valid_comment(f[5])) return false;
    strcpy(c->created, f[3]);
    c->hidden = *f[4] == '1';
    strcpy(c->text, f[5]);
    return true;
}

/* 读取评论并检查编号顺序 */
bool comments_load(App *app)
{
    FILE *in = fopen("comments.txt", "rb");
    if (!in) return errno == ENOENT;
    char line[640];
    // 保留文件中的顺序，避免重启后评论倒序
    Comment **tail = &app->comments;
    int last = 0;
    size_t row = 0;
    bool ok = true;
    while (fgets(line, sizeof line, in)) {
        ++row;
        size_t len = strlen(line);
        if (!len || line[len-1] != '\n') { ok = false; break; }
        line[--len] = '\0';
        if (len && line[len-1] == '\r') line[len-1] = '\0';
        Comment *c = calloc(1, sizeof *c);
        if (!c || !parse_comment(line, c) || (last && last <= c->id)
            || (!news_find(&app->news, c->news_id) && !news_find(&app->archive, c->news_id))) {
            free(c);
            ok = false;
            break;
        }
        *tail = c;
        tail = &c->next;
        last = c->id;
    }
    if (ferror(in)) ok = false;
    if (fclose(in)) ok = false;
    if (!ok) fprintf(stderr, "comments.txt 第 %zu 行读取失败。\n", row);
    return ok;
}
