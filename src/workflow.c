#include "workflow.h"
#include "storage.h"
#include <string.h>
#include <time.h>

// 判断当前用户能否阅读这篇新闻
bool visible(const App *app, const News *n)
{
    if (n && n->deleted_by) return is_admin(app);
    return n && (n->status == PUBLISHED || is_admin(app)
        || (app->current && app->current->id == n->author_id));
}

// 更新新闻，保存失败时恢复旧值
static bool replace(App *app, News *node, News update)
{
    News old = *node;
    update.next = old.next;
    *node = update;
    if (news_save(&app->news, "news.txt")) return true;
    *node = old;
    return false;
}

// 表单只提供这三个字段，作者、编号及审核状态由业务流程决定
static void copy_draft(News *target, const News *draft)
{
    memcpy(target->title, draft->title, sizeof target->title);
    memcpy(target->content, draft->content, sizeof target->content);
    target->category = draft->category;
}

// 提交新稿或重新提交被驳回的稿件
bool submit(App *app, int id, const News *draft)
{
    if (!category_name(draft->category) || app->categories.disabled[draft->category]) return false;
    if (!can_submit(app)) return false;
    News *old = NULL;
    News n = {0};
    if (id) {
        old = news_find_mut(&app->news, id);
        if (!old || old->status != REJECTED || old->author_id != app->current->id)
            return false;
        n.id = id;
    } else {
        // 新编号要避开归档里的旧编号
        int active = news_next_id(&app->news), archived = news_next_id(&app->archive);
        if (!active || !archived) return false;
        n.id = active > archived ? active : archived;
    }
    copy_draft(&n, draft);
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

// 通过或驳回待审稿件
bool review(App *app, int id, bool approve, const char *reason)
{
    if (!is_admin(app)) return false;
    News *node = news_find_mut(&app->news, id);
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
    return replace(app, node, n);
}

// 修改新闻的标题、正文和分类
bool edit_news(App *app, int id, const News *draft)
{
    News *node = news_find_mut(&app->news, id);
    if (!is_admin(app) || !node || !category_name(draft->category)) return false;
    if (draft->category != node->category && app->categories.disabled[draft->category])
        return false;
    // 修改内容时保留原作者和审核状态
    News updated = *node;
    copy_draft(&updated, draft);
    return news_valid(&updated) && replace(app, node, updated);
}

// 归档和恢复都先写目标表，再写来源表，避免中断后两边都没有原稿
static bool move_news(App *app, int id, bool restoring)
{
    if (!is_admin(app) || app->recovery_needed) return false;
    NewsList *from = restoring ? &app->archive : &app->news;
    NewsList *to = restoring ? &app->news : &app->archive;
    News **link = &from->head;
    while (*link && (*link)->id != id) link = &(*link)->next;
    News *node = *link;
    if (!node) return false;

    News copy = *node;
    if (restoring) {
        copy.deleted[0] = 0;
        copy.deleted_by = 0;
    } else {
        time_t now = time(NULL);
        struct tm *local = localtime(&now);
        if (!local || !strftime(copy.deleted, sizeof copy.deleted, "%Y-%m-%d %H:%M:%S", local))
            return false;
        copy.deleted_by = app->current->id;
    }
    if (!news_append(to, &copy)) return false;

    // 仅在写文件时跳过原节点，之后由 news_remove 统一维护尾指针和计数
    *link = node->next;
    bool ok = commit_move(to, from, restoring, &app->recovery_needed);
    *link = node;
    news_remove(ok ? from : to, id);
    return ok;
}

bool archive_news(App *app, int id)
{
    return move_news(app, id, false);
}

bool restore_news(App *app, int id)
{
    return move_news(app, id, true);
}

// 启动时核对在用表和归档表的重复记录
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
