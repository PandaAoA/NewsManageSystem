#include "extra.h"
#include "workflow.h"
#include "storage.h"
#include <string.h>
#include <time.h>

/* 判断当前用户能否阅读这篇新闻 */
bool visible(const App *app, const News *n)
{
    if (n && n->deleted_by) return is_admin(app);
    return n && (n->status == PUBLISHED || is_admin(app)
        || (app->current && app->current->id == n->author_id));
}

/* 按编号找到可修改的新闻节点 */
static News *find_node(App *app, int id)
{
    for (News *n = app->news.head; n; n = n->next)
        if (n->id == id) return n;
    return NULL;
}

/* 更新新闻，保存失败时恢复旧值 */
static bool replace(App *app, News *node, News update)
{
    News old = *node;
    update.next = old.next;
    *node = update;
    if (news_save(&app->news, "news.txt")) return true;
    *node = old;
    return false;
}

/* 提交新稿或重新提交被驳回的稿件 */
bool submit(App *app, int id, const News *draft)
{
    if (!category_name(draft->category) || app->categories.disabled[draft->category]) return false;
    if (!can_submit(app)) return false;
    News *old = find_node(app, id);
    if (id && (!old || old->status != REJECTED || old->author_id != app->current->id))
        return false;

    // 投稿人取当前登录账号
    News n = {0};
    memcpy(n.title, draft->title, sizeof n.title);
    memcpy(n.content, draft->content, sizeof n.content);
    n.category = draft->category;
    // 新编号要避开归档里的旧编号
    int active = news_next_id(&app->news), archived = news_next_id(&app->archive);
    if (!id && (!active || !archived)) return false;
    n.id = id ? id : (active > archived ? active : archived);
    n.author_id = app->current->id;
    n.status = is_admin(app) ? PUBLISHED : PENDING;
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    if (!local || !strftime(n.submitted, sizeof n.submitted, "%Y-%m-%d %H:%M:%S", local))
        return false;
    if (n.status == PUBLISHED) memcpy(n.published, n.submitted, 10);
    if (!news_valid(&n)) return false;
    // 重投沿用原编号，新稿才需要增加节点
    if (old) return replace(app, old, n);
    if (!news_append(&app->news, &n)) return false;
    if (news_save(&app->news, "news.txt")) return true;
    news_remove(&app->news, n.id);
    return false;
}

/* 通过或驳回待审稿件 */
bool review(App *app, int id, bool approve, const char *reason)
{
    if (!is_admin(app)) return false;
    News *node = find_node(app, id);
    if (!node || node->status != PENDING) return false;
    News n = *node;
    if (approve) {
        time_t now = time(NULL);
        struct tm *local = localtime(&now);
        if (!local || !strftime(n.published, sizeof n.published, "%Y-%m-%d", local))
            return false;
        n.status = PUBLISHED;
        n.reason[0] = '\0';
    } else {
        if (!reason || !reason[strspn(reason, " \t\n")] || strlen(reason) >= sizeof n.reason)
            return false;
        n.status = REJECTED;
        strcpy(n.reason, reason);
    }
    if (!replace(app, node, n)) return false;
    // 先保存审核结果，成功后再通知作者
    notify_author(app, node, approve ? "已通过" : "已驳回");
    return true;
}

/* 修改新闻的标题、正文和分类 */
bool edit_news(App *app, int id, const News *draft)
{
    News *node = find_node(app, id);
    if (!is_admin(app) || !node || !category_name(draft->category)) return false;
    if (draft->category != node->category && app->categories.disabled[draft->category])
        return false;
    /* 修改内容时保留原作者和审核状态 */
    News updated = *node;
    memcpy(updated.title, draft->title, sizeof updated.title);
    memcpy(updated.content, draft->content, sizeof updated.content);
    updated.category = draft->category;
    return news_valid(&updated) && replace(app, node, updated);
}

/* 将新闻移入回收站 */
bool archive_news(App *app, int id)
{
    if (!is_admin(app) || app->recovery_needed) return false;
    News *node = find_node(app, id);
    if (!node) return false;
    News copy = *node;
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    if (!local || !strftime(copy.deleted, sizeof copy.deleted, "%Y-%m-%d %H:%M:%S", local))
        return false;
    copy.deleted_by = app->current->id;
    if (!news_append(&app->archive, &copy)) return false;

    /* 写文件时跳过要删除的节点，成功后再释放 */
    News **link = &app->news.head;
    while (*link != node) link = &(*link)->next;
    *link = node->next;
    bool ok = commit_deletion(&app->news, &app->archive, &app->recovery_needed);
    *link = node;
    if (ok) news_remove(&app->news, id);
    else news_remove(&app->archive, id);
    return ok;
}

/* 启动时核对在用表和归档表的重复记录 */
bool reconcile(App *app)
{
    bool changed = false;
    for (const News *a = app->archive.head; a; a = a->next) {
        const News *n = news_find(&app->news, a->id);
        if (!n) continue;
        // 编号相同但内容不同，不能直接删除
        if (a->author_id != n->author_id || a->category != n->category ||
            a->status != n->status || strcmp(a->submitted, n->submitted) ||
            strcmp(a->published, n->published) || strcmp(a->title, n->title) ||
            strcmp(a->content, n->content) || strcmp(a->reason, n->reason)) {
            fprintf(stderr, "新闻 #%d 与归档内容冲突。\n", a->id);
            return false;
        }
        news_remove(&app->news, a->id);
        changed = true;
    }
    return !changed || news_save(&app->news, "news.txt");
}

/* 把归档新闻恢复到在用表 */
bool restore_news(App *app, int id)
{
    if (!is_admin(app) || app->recovery_needed) return false;
    News **link = &app->archive.head;
    while (*link && (*link)->id != id) link = &(*link)->next;
    News *node = *link;
    if (!node) return false;
    News copy = *node;
    copy.deleted[0] = 0;
    copy.deleted_by = 0;
    if (!news_append(&app->news, &copy)) return false;
    *link = node->next;
    // 恢复时先写在用表，防止两边都找不到原稿
    bool saved = news_save(&app->news, "news.txt");
    bool ok = saved && news_save(&app->archive, "news_del.txt");
    *link = node;
    if (ok) news_remove(&app->archive, id);
    else {
        news_remove(&app->news, id);
        app->recovery_needed = saved;
    }
    return ok;
}
