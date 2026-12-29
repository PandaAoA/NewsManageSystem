#include "ui.hpp"

namespace campus {
using namespace ftxui;

Element heading(const string& title, const string& subtitle) {
    auto header = hbox({text("  " + title) | bold, filler(), text(subtitle + "  ")});
    if (std::getenv("NO_COLOR")) return header | inverted;
    return header | bgcolor(Color::DarkSlateGray1) | color(Color::Black);
}

Element highlight(const string& input, const string& key) {
    if (key.empty()) return text(input);
    Elements pieces;
    size_t start = 0;
    for (;;) {
        size_t pos = input.find(key, start);
        pieces.push_back(text(input.substr(start, pos - start)));
        if (pos == string::npos) break;
        pieces.push_back(text(key) | bold | underlined);
        start = pos + key.size();
    }
    return hbox(std::move(pieces));
}

void UI::show(Component component, Action paint) {
    error.clear();
    current = std::move(component);
    after_draw = std::move(paint);
}

void UI::reset(View target) {
    view = target;
    filter = {};
    order = app.settings;
    page = cursor = 0;
    home();
}

// 快捷键、菜单名称和对应操作在同一处定义。
vector<Command> UI::menu() {
    vector<Command> items = {{'h', "新闻首页", [this] { reset(PUBLIC_FEED); }}};
    if (!app.current) {
        items.push_back({'l', "账号登录", [this] { credentials(false); }});
    } else {
        items.insert(items.end(), {
            {'f', "组合查询", [this] { search(); }},
            {'o', "临时排序", [this] { sort_form(false); }},
            {'c', "清除筛选", [this] { reset(view); }},
            {'m', "我的稿件", [this] { reset(MY_POSTS); }},
            {'g', "发稿统计", [this] { statistics(); }},
            {'y', "月度趋势", [this] { trend(); }},
            {'v', "分类分布", [this] { distribution(); }}
        });
        if (can_submit(&app))
            items.push_back({'a', is_admin(&app) ? "直接发布" : "投稿", [this] { compose(); }});
        if (is_admin(&app)) items.insert(items.end(), {
            {'r', "待审核", [this] { reset(QUEUE); }},
            {'t', "全部稿件", [this] { reset(ALL_POSTS); }},
            {'z', "回收站", [this] { reset(ARCHIVE); }},
            {'u', "账号管理", [this] { accounts(); }},
            {'k', "分类管理", [this] { categories(); }},
            {'s', "系统设置", [this] { sort_form(true); }}
        });
        items.push_back({'x', "退出登录", [this] { app.current = nullptr; reset(PUBLIC_FEED); }});
    }
    items.push_back({'q', "退出系统", [this] { quit = true; }});
    return items;
}

static Element selected(Element row, const EntryState& state) {
    if (state.focused) return row | inverted | bold;
    if (state.active) return row | ink(Color::Cyan) | bold;
    return row;
}

void UI::home(string notice) {
    static const char* titles[] = {"已发布新闻", "我的稿件", "待审核", "全部稿件", "删除归档"};
    QueryResult result{};
    if (!query_news(&app, view, &filter, order, &result)) notice = "查询失败，请重试。";
    int total = static_cast<int>(result.count);
    int limit = app.settings.page_size;
    int pages = total ? (total - 1) / limit + 1 : 1;
    page = std::clamp(page, 0, pages - 1);
    vector<const News*> rows;
    for (int i = page * limit; i < std::min(total, (page + 1) * limit); ++i)
        rows.push_back(result.rows[i].item);
    free(result.rows);
    cursor = std::clamp(cursor, 0, std::max(0, int(rows.size()) - 1));

    auto actions = menu();
    Values labels;
    for (auto& item : actions) labels.push_back(string(" ") + item.key + "   " + item.name + " ");
    auto left = MenuOption::Vertical();
    auto side = std::make_shared<int>(0);
    left.selected = side.get();
    left.entries = labels;
    left.entries_option.transform = [](const EntryState& s) { return selected(text(s.label), s); };
    auto nav = Menu(left);

    auto right = MenuOption::Vertical();
    right.entries = Values(std::max(size_t(1), rows.size()), "");
    right.selected = &cursor;
    right.focused_entry = cursor;
    right.entries_option.transform = [this, rows](const EntryState& s) {
        if (rows.empty()) return text("  暂无记录，按 h 返回首页") | dim;
        const News* n = rows.at(s.index);
        string date = *n->published ? n->published : n->submitted;
        Elements cells = {text(" " + to_string(n->id)) | size(WIDTH, EQUAL, 8)};
        int width = Terminal::Size().dimx;
        if (width >= 78) {
            cells.push_back(text(date.substr(0, 10) + "  "));
            cells.push_back(text(string(category_name(n->category)) + "  "));
        }
        if (width >= 96)
            cells.push_back(text(account_name(&app, n->author_id)) | size(WIDTH, EQUAL, 14));
        if (n->status != PUBLISHED) cells.push_back(text(string(status_name(n->status)) + "  ") | bold);
        cells.push_back(highlight(n->title, filter.title) | xflex);
        return selected(hbox(std::move(cells)), s);
    };
    auto list = Menu(right);
    auto body = Container::Horizontal({nav, list});
    list->TakeFocus();
    string user = app.current ? string(is_admin(&app) ? "管理员  " : "普通用户  ") + app.current->name : "访客模式";
    string sort = string(order.by_author ? "发布人" : "日期") + (order.descending ? "降序" : "升序");
    if (filter.category) sort += string("  ") + category_name(Category(filter.category));
    if (*filter.title) sort += string("  标题 ") + filter.title;
    if (*filter.content) sort += string("  正文 ") + filter.content;
    if (*filter.dates.start) sort += string("  ") + filter.dates.start + " ~ " + filter.dates.end;
    auto digits = std::make_shared<string>();
    auto layout = Renderer(body, [=] {
        auto sidebar = vbox({text(" 菜单") | bold, separator(), nav->Render() | vscroll_indicator | yframe | flex})
            | size(WIDTH, EQUAL, 17);
        int width = Terminal::Size().dimx;
        string columns = width >= 78 ? " 编号   日期        分类  " : " 编号   ";
        if (width >= 96) columns += "发布人        ";
        auto articles = vbox({
            hbox({text(string(" ") + titles[view] + "  ·  共 " + to_string(total) + " 条") | bold,
                  filler(), text(to_string(page+1) + "/" + to_string(pages) + " 页 ")}),
            separator(), text(" " + sort) | dim,
            text(columns + "标题") | bold,
            list->Render() | vscroll_indicator | yframe | flex
        }) | flex;
        string status = digits->empty() ? notice : "新闻编号  " + *digits + "   Enter 打开";
        return vbox({heading("校园新闻发布管理系统", user), separator(),
            hbox({sidebar, separator(), articles}) | flex, separator(),
            text(" " + (status.empty() ? "输入编号后回车阅读   Esc 首页" : status)) | ink(Color::Cyan),
            text(" Tab 切换   ↑↓ 选择   Enter 打开   n/p 翻页   q 退出") | dim}) | border;
    });
    show(layout | CatchEvent([=](Event e) {
        if (e == Event::Escape) { reset(PUBLIC_FEED); return true; }
        if (e.is_mouse() && e.mouse().button == Mouse::Left && e.mouse().motion == Mouse::Pressed) {
            if (layout->OnEvent(e)) {
                if (nav->Focused()) actions.at(*side).run();
                else if (!rows.empty()) detail(rows.at(cursor)->id);
            }
            return true;
        }
        if (e == Event::Tab || e == Event::TabReverse) {
            (list->Focused() ? nav : list)->TakeFocus();
        } else if (e == Event::ArrowLeft) nav->TakeFocus();
        else if (e == Event::ArrowRight) list->TakeFocus();
        else if (e == Event::Backspace && !digits->empty()) digits->pop_back();
        else if (e == Event::Return) {
            if (!digits->empty()) detail(number(digits->c_str()));
            else if (nav->Focused()) actions.at(*side).run();
            else if (!rows.empty()) detail(rows.at(cursor)->id);
        } else if (e == Event::PageDown || e == Event::n || e == Event::PageUp || e == Event::p) {
            page += e == Event::PageDown || e == Event::n ? 1 : -1;
            cursor = 0;
            home();
        } else if (e.is_character() && e.character().size() == 1) {
            char key = e.character()[0];
            if (key >= '0' && key <= '9') {
                if (digits->size() < 11) *digits += key;
            } else {
                for (const auto& item : actions)
                    if (key == item.key) { item.run(); break; }
            }
        } else return false;
        return true;
    }));
}
} // namespace campus
