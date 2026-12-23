#include "terminal.h"
#include "image.h"
#include "extra.h"
#include "console.h"
#include "tui.h"
#include "settings.h"
#include "query.h"
#include "comment.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include <errno.h>
#include <limits.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#include <termios.h>
#endif

/* 读取一行输入，过长时丢弃多余字符 */
static bool read_line(const char *prompt, char *buf, size_t cap)
{
    if (ui_active()) {
        buf[0] = 0;
        return ui_prompt(prompt,buf,cap,false);
    }
    for (;;) {
        tone(ACCENT);
        ui_text(prompt);
        tone(NORMAL);
        fflush(stdout);
        size_t len = 0;
        bool bad = false;
        int c;
        while ((c = getchar()) != EOF && c != '\n') {
            if (c == '\r') continue;
            if (!c || len == cap - 1) bad = true;
            else buf[len++] = (char)c;
        }
        if (c == EOF && !len) return false;
        if (!bad) {
            buf[len] = '\0';
            return true;
        }
        ui_print("输入无效或超过 %zu 字节，请重新输入。\n", cap - 1);
    }
}

/* 把输入转换成正整数编号 */
static int positive_id(const char *s)
{
    if (!*s || strspn(s, "0123456789") != strlen(s)) return 0;
    errno = 0;
    long value = strtol(s, NULL, 10);
    return errno || value > INT_MAX ? 0 : (int)value;
}

/* 录入新稿或修改已有稿件 */
static void compose(App *app, int id)
{
    // 管理员可以保留原内容，作者重投要重新填写
    bool editing = id && is_admin(app);
    screen(editing ? "编辑新闻" : id ? "修改重投（重新填写全部内容）" : "录入新闻");
    const News *original = editing ? news_find(&app->news, id) : NULL;
    News n = {0};
    char field[32];
    if (!read_line(editing ? "新标题（回车保留）> " : "标题（回车取消）> ",
                   n.title, sizeof n.title)) return;
    if (!n.title[0]) {
        if (!original) return;
        strcpy(n.title, original->title);
    }
    for (;;) {
        for (int i = 0; i < 3; ++i) {
            int k = app->categories.order[i];
            if (!app->categories.disabled[k]) ui_print("[%d] %s  ", k, category_name((Category)k));
        }
        if (!read_line(editing ? "分类（回车保留）> " : "分类（回车取消）> ", field, sizeof field)) return;
        if (!field[0]) {
            if (!original) return;
            n.category = original->category;
            break;
        }
        n.category = (Category)positive_id(field);
        if (category_name(n.category) && !app->categories.disabled[n.category]) break;
        ui_line("分类不存在或已停用。");
    }

    ui_line("正文（最多 8191 字节，单独一行 . 保存，/cancel 取消）");
    if (editing) ui_line("直接输入 . 保留原正文。");
    size_t used = 0;
    bool first = true;
    char line[sizeof n.content];
    while (true) {
        if (!read_line("> ", line, sizeof line) || !strcmp(line, "/cancel")) return;
        if (!strcmp(line, ".")) break;
        size_t len = strlen(line);
        if (used + len + !first >= sizeof n.content) {
            ui_line("正文空间不足，本行未加入。请缩短后重输。");
            continue;
        }
        /* 从第二行开始，先加换行符 */
        if (!first) n.content[used++] = '\n';
        first = false;
        memcpy(n.content + used, line, len + 1);
        used += len;
    }

    if (original) {
        if (first) strcpy(n.content, original->content);
        ui_line(edit_news(app, id, &n) ? "新闻已更新。" : "修改失败，原稿保留。");
        return;
    }
    if (!submit(app, id, &n)) ui_line("提交失败，已撤销本次修改。请检查内容、权限和文件。");
    else ui_print("新闻 #%d %s\n", id ? id : app->news.tail->id,
                is_admin(app) ? "已发布" : "已提交，等待审核");
}

/* 读取密码并关闭回显 */
static bool password_input(char *buf, size_t cap)
{
    if (ui_active()) {
        buf[0]=0;
        return ui_prompt("密码（8 至 127 字节）",buf,cap,true);
    }
#ifdef _WIN32
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode;
    bool tty = GetConsoleMode(input, &mode) != 0;
    if (tty && !SetConsoleMode(input, mode & ~ENABLE_ECHO_INPUT)) return false;
#else
    struct termios old;
    bool tty = isatty(0);
    if (tty) {
        if (tcgetattr(0, &old)) return false;
        struct termios hidden = old;
        hidden.c_lflag &= ~ECHO;
        if (tcsetattr(0, TCSANOW, &hidden)) return false;
    }
#endif
    bool ok = read_line("密码（8 至 127 字节）> ", buf, cap);
#ifdef _WIN32
    if (tty) SetConsoleMode(input, mode);
#else
    if (tty) tcsetattr(0, TCSANOW, &old);
#endif
    ui_line("");
    return ok;
}

/* 读取账号和密码，登录或创建用户 */
static bool credentials(App *app, bool create)
{
    char name[32], password[128];
    if (ui_active()) screen(create ? (app->users ? "新建账号" : "首次启动 · 创建管理员") : "账号登录");
    if (!read_line("账号（不含空格，回车取消）> ", name, sizeof name) || !name[0]
        || !password_input(password, sizeof password)) return false;
    bool ok = create ? create_account(app, name, password) : login(app, name, password);
    if (!ok) ui_line(create ? "创建失败，请检查账号是否重复、密码长度和文件权限。" : "账号或密码错误。");
    else if (create) ui_print("已创建账号 #%d  %s\n", app->users->id, name);
    return ok;
}

/* 管理账号和投稿权限 */
static void manage(App *app)
{
    if (!is_admin(app)) return;
    screen("账号与投稿授权");
    for (const User *u = app->users; u; u = u->next)
        ui_print("#%-4d %s  %s\n", u->id, u->name,
               u->admin ? "管理员" : u->can_submit ? "允许投稿" : "未授权");
    char cmd[32], id[32];
    if (!read_line("[c] 新建普通账号  [e] 改名或重置密码  [+] 授权  [-] 撤权  回车返回 > ", cmd, sizeof cmd)) return;
    if (!strcmp(cmd, "c")) credentials(app, true);
    else if (!strcmp(cmd, "e")) {
        char name[32], password[128];
        if (!read_line("账号编号 > ", id, sizeof id) ||
            !read_line("新账号名（回车保留）> ", name, sizeof name)) return;
        ui_line("新密码留空表示保留原密码。");
        if (password_input(password, sizeof password))
            ui_line(update_account(app, positive_id(id), name, password) ?
                "账号已更新。" : "更新失败，请检查编号、重名、密码长度及文件。");
    }
    else if ((!strcmp(cmd, "+") || !strcmp(cmd, "-"))
             && read_line("普通用户编号 > ", id, sizeof id))
        ui_line(set_permission(app, positive_id(id), *cmd == '+') ? "权限已更新。" : "权限更新失败。");
}

/* 取得审核状态的中文名称 */
static const char *status_name(const News *n)
{
    return n->status == PUBLISHED ? "已发布" : n->status == PENDING ? "待审核" : "已驳回";
}

/* 修改分类或显示设置 */
static void configure(App *app, bool categories)
{
    char field[32];
    if (categories) {
        screen("分类管理");
        Categories c = app->categories;
        for (int i = 0; i < 3; ++i) {
            int k = c.order[i];
            ui_print("[%d] %s  %s\n", k, category_name((Category)k), c.disabled[k] ? "停用" : "启用");
        }
        if (!read_line("输入编号切换启用状态，或输入三位顺序如 312 > ", field, sizeof field)
            || !*field) return;
        if (strlen(field) == 3) {
            for (int i = 0; i < 3; ++i) c.order[i] = field[i] - '0';
        } else {
            int k = positive_id(field);
            if (k < 1 || k > 3) { ui_line("无效编号。"); return; }
            c.disabled[k] = !c.disabled[k];
        }
        ui_line(set_categories(app, c) ? "分类已更新。" : "保存失败，顺序不能重复，至少启用一类。");
    } else {
        screen("系统设置");
        Settings s = app->settings;
        ui_print("当前每页 %d 条，按%s%s。\n", s.page_size,
               s.by_author ? "发布人" : "日期", s.descending ? "降序" : "升序");
        if (!read_line("每页条数（1 至 50，回车取消）> ", field, sizeof field) || !*field) return;
        s.page_size = positive_id(field);
        if (!read_line("[1] 日期升序 [2] 日期降序 [3] 发布人升序 [4] 发布人降序 > ",
                       field, sizeof field)) return;
        int mode = positive_id(field);
        if (mode < 1 || mode > 4) { ui_line("无效排序选项。"); return; }
        s.by_author = mode > 2;
        s.descending = mode % 2 == 0;
        ui_line(set_settings(app, s) ? "设置已保存。" : "设置无效或保存失败。");
    }
}

/* 显示新闻详情并处理评论、审核等操作 */
static bool detail(App *app, int id, bool archived, const NewsFilter *filter)
{
    // 先按列表选对链表，再检查这篇新闻是否可见
    const News *n = news_find(archived ? &app->archive : &app->news, id);
    if (!visible(app, n)) {
        ui_line("无效操作或新闻不存在。");
        return true;
    }
    screen(archived ? "删除归档 · 回收站" : "新闻详情");
    tone(EMPHASIS);
    ui_print("#%d  ", n->id);
    highlight(n->title,filter->title,0);
    ui_line("");
    tone(NORMAL);
    ui_print("[%s]  作者 #%d %s    %s  %s\n", category_name(n->category), n->author_id,
           account_name(app, n->author_id), status_name(n),
           n->status == PUBLISHED ? n->published : n->submitted);
    rule();
    if (!archived && n->status == PUBLISHED && !record_read(app,id))
        ui_line("阅读次数未能保存。");
    if (n->status == PUBLISHED)
        ui_print("阅读 %d 次  热度 %zu\n",reads(app,id),score(app,id));
    const char *date = pin_date(app,id);
    if (!archived && date)
        ui_print("%s  %s\n", pinned(app,id) ? "已置顶" : "置顶已过期", *date ? date : "长期");
    highlight(n->content,filter->content,0);
    ui_line("");
    bool image = show_image(id);
    if (image && (!app->current || archived)) {
        char choice[16];
        if (read_line("[i] 查看大图，回车继续 > ",choice,sizeof choice) && !strcmp(choice,"i"))
            ui_line(open_image(id) ? "已请求打开图片。" : "无法打开图片。");
    }
    if (n->status == REJECTED) ui_print("驳回原因：%s\n", n->reason);
    if (archived) ui_print("删除时间 %s  操作人 #%d %s\n", n->deleted, n->deleted_by,
                         account_name(app, n->deleted_by));
    if (!app->current) return true;
    if (n->status == PUBLISHED) {
        rule();
        size_t shown = 0;
        tone(EMPHASIS);
        ui_line("读者评论");
        tone(NORMAL);
        for (const Comment *c = app->comments; c; c = c->next) {
            if (c->news_id != id || (c->hidden && !is_admin(app))) continue;
            ++shown;
            ui_print("#%d %s  %s  %s%s\n", c->id, account_name(app, c->author_id),
                   c->created, c->hidden ? "[已隐藏] " : "", c->text);
        }
        if (!shown) ui_line("暂无评论。");
        rule();
    }
    if (archived) {
        char answer[32];
        if (!read_line("[u] 恢复此稿，回车返回 > ",answer,sizeof answer) || strcmp(answer,"u"))
            return false;
        if (!read_line("输入 YES 确认恢复原审核状态 > ",answer,sizeof answer) || strcmp(answer,"YES"))
            return false;
        if (restore_news(app,id)) ui_line("新闻已恢复。");
        else ui_line(app->recovery_needed ? "恢复中断，请重启对账。" : "恢复失败。");
        return true;
    }
    bool admin = is_admin(app);
    // 只有原作者仍有投稿权时才允许修改重投
    bool retry = n->status == REJECTED && can_submit(app) && app->current->id == n->author_id;
    if (admin) command_line("[e] 编辑   [d] 删除归档");
    if (admin && n->status == PENDING) command_line("[y] 通过   [r] 驳回");
    if (retry) command_line("[e] 修改重投");
    if (n->status == PUBLISHED) command_line(admin ? "[c] 评论   [b] 隐藏评论" : "[c] 评论");
    bool attach = admin || (can_submit(app) && n->author_id == app->current->id && n->status != PUBLISHED);
    if (attach) command_line("[j] 设置配图");
    if (admin && n->status == PUBLISHED) command_line("[p] 置顶与期限");
    if (n->status == PUBLISHED) command_line(starred(app,id) ? "[w] 取消收藏" : "[w] 收藏");
    if (!attach && !image && n->status != PUBLISHED) return true;
    char cmd[32], field[512];
    if (!read_line("操作（回车返回）> ", cmd, sizeof cmd) || !*cmd) return false;
    if (image && !strcmp(cmd,"i")) ui_line(open_image(id) ? "已请求打开图片。" : "无法打开图片。");
    else if (attach && !strcmp(cmd,"j")) {
        if (read_line("PNG/JPEG 文件路径（不加引号，- 移除，回车取消）> ",field,sizeof field) && *field)
            ui_line(attach_image(app,id,field) ? "配图已更新。" : "配图失败，请检查路径、格式和大小。");
    } else if (!strcmp(cmd,"p") && admin && n->status == PUBLISHED) {
        if (read_line("截止日 YYYY-MM-DD，+ 长期，- 取消置顶，回车返回 > ",field,sizeof field) && *field)
            ui_line(set_pin(app,id,!strcmp(field,"-") ? NULL : !strcmp(field,"+") ? "" : field)
                 ? "置顶设置已更新。" : "日期无效或保存失败。");
    } else if (!strcmp(cmd,"w") && n->status == PUBLISHED) {
        if (toggle_star(app,id)) ui_line(starred(app,id) ? "已收藏。" : "已取消收藏。");
        else ui_line("收藏更新失败。");
    } else if (!strcmp(cmd, "e") && (admin || retry)) compose(app, id);
    else if (!strcmp(cmd, "d") && admin) {
        if (!read_line("确认删除并归档？输入 YES 确认 > ", field, sizeof field) ||
            strcmp(field, "YES")) return true;
        if (archive_news(app, id)) ui_line("新闻已归档。");
        else if (app->recovery_needed) fprintf(stderr, "归档已写入，请重启完成对账。\n");
        else ui_line("归档失败，原稿保留。");
    } else if (!strcmp(cmd, "c") && n->status == PUBLISHED) {
        if (read_line("评论（回车取消）> ", field, sizeof field) && *field)
            ui_line(add_comment(app, id, field) ? "评论已发布。" : "评论失败。");
    } else if (!strcmp(cmd, "b") && admin) {
        if (read_line("隐藏评论编号 > ", field, sizeof field))
            ui_line(hide_comment(app, id, positive_id(field)) ? "评论已隐藏。" : "操作失败。");
    } else if (admin && n->status == PENDING && (!strcmp(cmd, "y") || !strcmp(cmd, "r"))) {
        char reason[256] = {0};
        if (*cmd == 'r' && !read_line("驳回原因 > ", reason, sizeof reason)) return true;
        ui_line(review(app, id, *cmd == 'y', reason) ? "审核已保存。" : "审核失败，请检查原因和文件。");
    } else ui_line("无效操作。");
    return true;
}

/* 读取查询日期或时间段 */
static bool ask_dates(DateRange *dates)
{
    char input[64];
    ui_line("示例  2026  2026-03  2026-03-01");
    ui_line("区间  2026-03-01~2026-03-31");
    if (!read_line("发布日期（回车不限）> ",
                   input, sizeof input)) return false;
    if (parse_range(input, dates)) return true;
    ui_line("日期无效或起止颠倒。");
    return false;
}

/* 填写组合查询条件 */
static bool ask_filter(NewsFilter *filter)
{
    screen("筛选当前列表 · 各项同时满足，留空表示不限");
    NewsFilter f = {0};
    char category[16];
    if (!read_line("标题关键字 > ", f.title, sizeof f.title)
        || !read_line("正文关键字 > ", f.content, sizeof f.content)
        || !read_line("分类 [1] 通知 [2] 公告 [3] 简讯 > ", category, sizeof category))
        return false;
    if (*category) {
        f.category = positive_id(category);
        if (!category_name((Category)f.category)) { ui_line("分类编号无效。"); return false; }
    }
    if (!ask_dates(&f.dates)) return false;
    *filter = f;
    return true;
}

/* 显示指定时间段内的发稿统计 */
static void statistics(const App *app)
{
    screen(is_admin(app) ? "全员发稿统计" : "本人发稿统计");
    DateRange dates;
    if (!ask_dates(&dates)) return;
    AuthorCount *rows;
    size_t count;
    if (!publication_counts(app, dates, &rows, &count)) { ui_line("无法生成统计。"); return; }
    if (dates.start[0]) ui_print("%s 至 %s（含首尾）\n", dates.start, dates.end);
    else ui_line("全部日期");
    ui_line("按首次发布日计，含归档，不计未发布稿。");
    author_chart(app, rows, count);
    free(rows);
}

/* 按年份查看各月发稿量 */
static void yearly_trend(const App *app)
{
    screen(is_admin(app) ? "全员月度发稿趋势" : "本人月度发稿趋势");
    char year[32];
    if (!read_line("输入四位年份（回车取消）> ", year, sizeof year) || !year[0]) return;
    size_t months[12];
    if (!monthly_counts(app, year, months)) { ui_line("年份无效，请输入 0001 至 9999。"); return; }
    ui_print("%s 年  ", year);
    trend_chart(months);
}

static const char *const titles[] = {"已发布新闻", "我的稿件", "待审核", "全部稿件", "删除归档", "我的收藏", "校园热榜"};

/* 统计当前查询结果的分类占比 */
static void distribution(const App *app, View view, const NewsFilter *f, Settings order)
{
    screen("当前列表 · 分类分布");
    Row *rows;
    if (!query_news(app, view, f, order, &rows)) { ui_line("查询失败。"); return; }
    ui_line(titles[view]);
    category_chart(rows);
    free_rows(rows);
}

/* 按页输出文本模式的新闻列表 */
static size_t display_page(const App *app, View view, size_t page,
                           const NewsFilter *f, Settings order)
{
    if (app->current) {
        if (view == HOT) ui_line("热度降序 = 阅读次数 + 可见评论 × 3 + 收藏 × 5");
        ui_print(view == HOT ? "同分排序：%s%s" : "排序：%s%s", order.by_author ? "发布人" : "日期", order.descending ? "降序" : "升序");
        if (*f->title) ui_print("  标题含「%s」", f->title);
        if (*f->content) ui_print("  正文含「%s」", f->content);
        if (f->category) ui_print("  %s", category_name((Category)f->category));
        if (*f->dates.start) ui_print("  %s 至 %s", f->dates.start, f->dates.end);
        ui_line("");
    }
    Row *head;
    if (!query_news(app, view, f, order, &head)) { ui_line("查询失败。"); return 0; }
    size_t total = 0;
    rule();
    if (head) table_header();
    for (Row *row = head; row; row = row->next) {
        if (total / app->settings.page_size == page) table_news(app, row->item, f->title, view == HOT);
        ++total;
    }
    free_rows(head);
    return total;
}

/* 查看并标记已读消息 */
static void inbox(App *app)
{
    screen("消息中心");
    int total = 0;
    for (const Extra *e = app->extras; e; e = e->next) {
        if (e->kind != MESSAGE || e->user_id != app->current->id) continue;
        ui_print("[%s] #%d  %s\n", e->value ? "未读" : "已读",e->news_id,e->text);
        ++total;
    }
    if (!total) ui_line("暂无消息。");
    if (unread(app) && !mark_read(app)) ui_line("已读状态保存失败。");
}

/* 根据菜单选择调用对应功能 */
void console_run(App *app)
{
    char cmd[32];
    if (!app->users) {
        screen("首次启动 · 创建管理员");
        if (!credentials(app, true)) return;
        app->current = app->users;
    }
    size_t page = 0;
    View view = PUBLIC_FEED;
    NewsFilter filter = {0};
    Settings order = app->settings;
    for (;;) {
        if (ui_active()) {
            if (!ui_home(app, view, titles[view], &filter, order, &page, cmd) || !strcmp(cmd,"q")) return;
        } else {
            screen(titles[view]);
            if (app->current) ui_print("%s  #%d %s  %s\n", is_admin(app) ? "管理员" : "普通用户",
                app->current->id, app->current->name, can_submit(app) ? "可投稿" : "无投稿权");
            else ui_line("访客模式");
            size_t total = display_page(app, view, page, &filter, order);
            size_t pages = total ? (total - 1) / app->settings.page_size + 1 : 1;
            if (page >= pages) { page = pages - 1; continue; }
            if (!total) ui_line("暂无记录。可切换列表或清除筛选条件。");
            rule();
            ui_print("第 %zu / %zu 页    共 %zu 条\n", page + 1, pages, total);
            command_line("[编号] 阅读  [p/n] 翻页  [h] 首页  [q] 退出");
            if (!app->current) command_line("[l] 登录");
            else {
                command_line("[w] 我的收藏  [b] 热榜  [in] 消息中心");
                if (unread(app)) ui_print("未读消息 %d 条\n",unread(app));
                command_line("[f] 组合查询  [o] 临时排序  [c] 清除条件  [v] 分类分布");
                command_line("[g] 发稿统计  [y] 月度趋势  [m] 我的稿件  [x] 退出登录");
            }
            if (is_admin(app)) {
                command_line("[a] 直接发布  [r] 待审核  [t] 全部稿件  [z] 删除归档");
                command_line("[u] 账号管理  [k] 分类管理  [s] 系统设置");
            } else if (can_submit(app)) command_line("[a] 投稿");
            if (!read_line("选择 > ", cmd, sizeof cmd) || !strcmp(cmd, "q")) return;
            if (!*cmd) continue;
            if (!strcmp(cmd, "p") || !strcmp(cmd, "n")) {
                if (*cmd == 'p' && page) --page;
                else if (*cmd == 'n' && page + 1 < pages) ++page;
                else if (!read_line("已到分页边界，回车返回 ", cmd, sizeof cmd)) return;
                continue;
            }
        }
        if (app->current && !strcmp(cmd, "f")) {
            if (ask_filter(&filter)) page = 0;
            else if (!read_line("回车返回 ", cmd, sizeof cmd) && !ui_active()) return;
            continue;
        }
        if (app->current && !strcmp(cmd, "o")) {
            if (!read_line("[1] 日期升序 [2] 日期降序 [3] 发布人升序 [4] 发布人降序 > ",
                           cmd, sizeof cmd)) continue;
            int mode = positive_id(cmd);
            if (mode >= 1 && mode <= 4) {
                order.by_author = mode > 2;
                order.descending = mode % 2 == 0;
                page = 0;
            } else {
                ui_line("排序选项无效。");
                if (!read_line("回车返回 ", cmd, sizeof cmd) && !ui_active()) return;
            }
            continue;
        }
        if (app->current && !strcmp(cmd, "c")) {
            filter = (NewsFilter){0};
            order = app->settings;
            page = 0;
            continue;
        }
        // 切换列表时重新开始分页
        if (!strcmp(cmd, "h")) view = PUBLIC_FEED;
        else if (app->current && !strcmp(cmd,"w")) view = FAVORITES;
        else if (app->current && !strcmp(cmd,"b")) view = HOT;
        else if (!strcmp(cmd, "m") && app->current) view = MY_POSTS;
        else if (!strcmp(cmd, "r") && is_admin(app)) view = QUEUE;
        else if (!strcmp(cmd, "z") && is_admin(app)) view = ARCHIVE;
        else if (!strcmp(cmd, "t") && is_admin(app)) view = ALL_POSTS;
        else if (!strcmp(cmd, "x") && app->current) {
            app->current = NULL;
            view = PUBLIC_FEED;
        } else if (!strcmp(cmd, "l") && !app->current) {
            if (!credentials(app, false) && !read_line("回车返回 ", cmd, sizeof cmd) && !ui_active()) return;
            view = PUBLIC_FEED;
        } else {
            if (app->current && !strcmp(cmd, "g")) statistics(app);
            else if (app->current && !strcmp(cmd,"in")) inbox(app);
            else if (app->current && !strcmp(cmd, "y")) yearly_trend(app);
            else if (app->current && !strcmp(cmd, "v")) distribution(app, view, &filter, order);
            else if (!strcmp(cmd, "u") && is_admin(app)) manage(app);
            else if (!strcmp(cmd, "a") && can_submit(app)) compose(app, 0);
            else if (is_admin(app) && (!strcmp(cmd, "k") || !strcmp(cmd, "s")))
            {
                configure(app, *cmd == 'k');
                if (*cmd == 's') { order = app->settings; page = 0; }
            }
            else if (!detail(app, positive_id(cmd), view == ARCHIVE, &filter)) continue;
            if (app->recovery_needed) return;
            if (!read_line("\n按回车返回列表 ", cmd, sizeof cmd) && !ui_active()) return;
            continue;
        }
        /* 切换列表或退出登录时清除条件，防止个人搜索词残留在访客界面。 */
        filter = (NewsFilter){0};
        order = app->settings;
        page = 0;
    }
}
