#include "ui.hpp"

namespace campus {
using namespace ftxui;

// 每张表单拥有自己的输入值。保存回调只在提交时把通过校验的内容交给 C。
void UI::form(string title, vector<Field> fields, std::function<void(const Values&)> save) {
    auto values = std::make_shared<Values>(fields.size());
    Components inputs;
    for (size_t i = 0; i < fields.size(); ++i) {
        auto& field = fields[i];
        values->at(i) = field.initial;
        InputOption opt = InputOption::Default();
        opt.password = field.type == Password;
        opt.multiline = field.type == Body;
        opt.cursor_position = int(field.initial.size());
        inputs.push_back(Input(&values->at(i), field.hint, opt));
    }
    auto commit = [=] { save(*values); };
    auto cancel = [this] { if (app.users) home(); else quit = true; };
    auto buttons = Container::Horizontal({Button(" 提交 ", commit), Button(" 取消 ", cancel)});
    auto controls = Container::Vertical(inputs);
    controls->Add(buttons);
    auto layout = Renderer(controls, [=] {
        Elements rows;
        for (size_t i = 0; i < fields.size(); ++i) {
            auto entry = inputs[i]->Render();
            if (fields[i].type == Body) entry = entry | size(HEIGHT, EQUAL, 6);
            rows.push_back(text(" " + fields[i].label) | bold);
            rows.push_back(entry | (inputs[i]->Focused() ? borderDouble : border));
        }
        rows.push_back(buttons->Render() | center);
        return vbox({heading(title), vbox(std::move(rows)) | yframe | flex,
                     text(error) | ink(Color::RedLight),
                     text(" Tab 切换   Enter 下一项 / 提交   Ctrl+S 保存   Esc 取消") | dim})
            | border | size(WIDTH, LESS_THAN, 78) | center;
    });
    show(layout | CatchEvent([=](Event e) {
        if (e == Event::Escape) { cancel(); return true; }
        if (e == Event::CtrlS) { commit(); return true; }
        if (e != Event::Return) return false;
        for (size_t i = 0; i < inputs.size(); ++i) {
            if (!inputs[i]->Focused() || fields[i].type == Body) continue;
            if (i + 1 < inputs.size()) inputs[i+1]->TakeFocus();
            else commit();
            return true;
        }
        return false;
    }));
}

void UI::credentials(bool create) {
    bool first = !app.users;
    form(first ? "首次启动 · 创建管理员" : create ? "新建普通账号" : "账号登录",
         {{"账号", "不含空格，最多 31 字节"}, {"密码", "8 至 127 字节", "", Password}},
         [=](const Values& v) {
        if (create) {
            if (!create_account(&app, v[0].c_str(), v[1].c_str())) {
                error = "创建失败，请检查账号、密码长度及文件权限。";
                return;
            }
            if (first) app.current = app.users;
            home("已创建账号 #" + to_string(app.users->id) + "  " + v[0]);
        } else if (login(&app, v[0].c_str(), v[1].c_str())) reset(PUBLIC_FEED);
        else error = "账号或密码错误。";
    });
}

void UI::compose(int id) {
    const News* original = id ? news_find(&app.news, id) : nullptr;
    bool editing = original && is_admin(&app);
    string choices;
    for (int k : app.categories.order)
        if (!app.categories.disabled[k]) choices += to_string(k) + " " + category_name(Category(k)) + "   ";
    form(editing ? "编辑新闻" : id ? "修改重投" : "录入新闻",
         {{"标题", "最多 255 字节", original ? original->title : ""},
          {"分类   " + choices, "输入分类编号", original ? to_string(original->category) : ""},
          {"正文   Enter 换行，Ctrl+S 提交", "最多 8191 字节", original ? original->content : "", Body}},
         [=](const Values& v) {
        News draft{};
        int category = number(v[1].c_str());
        if (category < 1 || category > CATEGORY_COUNT ||
            (app.categories.disabled[category] && !(editing && category == original->category))) {
            error = "分类不存在或已停用。"; return;
        }
        if (v[0].empty() || v[0].size() >= sizeof draft.title ||
            v[2].empty() || v[2].size() >= sizeof draft.content) {
            error = "请检查标题和正文是否为空或超长。"; return;
        }
        draft.category = Category(category);
        std::strcpy(draft.title, v[0].c_str());
        std::strcpy(draft.content, v[2].c_str());
        if (editing ? !edit_news(&app, id, &draft) : !submit(&app, id, &draft)) {
            error = "保存失败，请检查内容、权限和数据文件。"; return;
        }
        home("新闻 #" + to_string(id ? id : app.news.tail->id) +
             (editing ? " 已更新" : is_admin(&app) ? " 已发布" : " 已提交，等待审核"));
    });
}

static const string dates = "日期可留空，例如 2025、2025-03、2025-03-01~2025-03-31";

void UI::search() {
    form("组合查询 · 留空不限", {{"标题关键字"}, {"正文关键字"},
         {"分类", "1 通知   2 公告   3 简讯"}, {"发布日期", dates}}, [this](const Values& v) {
        NewsFilter f{};
        if (v[0].size() >= sizeof f.title || v[1].size() >= sizeof f.content) {
            error = "关键字过长。"; return;
        }
        if (!v[2].empty()) {
            f.category = number(v[2].c_str());
            if (f.category < 1 || f.category > CATEGORY_COUNT) { error = "分类编号无效。"; return; }
        }
        if (!parse_range(v[3].c_str(), &f.dates)) { error = "日期无效或起止颠倒。"; return; }
        std::strcpy(f.title, v[0].c_str());
        std::strcpy(f.content, v[1].c_str());
        filter = f;
        page = cursor = 0;
        home();
    });
}

void UI::sort_form(bool defaults) {
    vector<Field> fields;
    if (defaults) fields.push_back({"每页条数", "1 至 " + to_string(MAX_PAGE_SIZE)});
    fields.push_back({"排序方式", "1 日期升序   2 日期降序   3 发布人升序   4 发布人降序"});
    form(defaults ? "系统设置" : "临时排序", fields, [=](const Values& v) {
        int mode = number(v.back().c_str());
        if (mode < 1 || mode > 4) { error = "排序选项无效。"; return; }
        Settings next{defaults ? number(v[0].c_str()) : app.settings.page_size, mode > 2, mode % 2 == 0};
        if (defaults && !set_settings(&app, next)) { error = "每页条数无效或设置保存失败。"; return; }
        order = next;
        page = cursor = 0;
        home(defaults ? "设置已保存。" : "");
    });
}

void UI::categories() {
    string current_order;
    for (int k : app.categories.order)
        current_order += to_string(k) + " " + category_name(Category(k)) +
                         (app.categories.disabled[k] ? " 停用   " : " 启用   ");
    form("分类管理", {{current_order, "输入单个编号切换状态，或输入完整顺序如 312"}}, [this](const Values& v) {
        Categories c = app.categories;
        if (v[0].size() == CATEGORY_COUNT) {
            for (int i = 0; i < CATEGORY_COUNT; ++i) c.order[i] = v[0][i] - '0';
        } else {
            int k = number(v[0].c_str());
            if (k < 1 || k > CATEGORY_COUNT) { error = "编号无效。"; return; }
            c.disabled[k] = !c.disabled[k];
        }
        if (set_categories(&app, c)) home("分类已更新。");
        else error = "保存失败，编号不能重复，至少启用一类。";
    });
}

void UI::accounts() {
    Elements rows;
    for (auto u = app.users; u; u = u->next) {
        string role = u->admin ? "管理员" : u->can_submit ? "允许投稿" : "未授权";
        rows.push_back(hbox({text(" #" + to_string(u->id)) | size(WIDTH, EQUAL, 9),
                             text(u->name) | size(WIDTH, EQUAL, 34), text(role)}));
    }
    auto permission = [this](bool grant) {
        form(grant ? "授权投稿" : "撤销投稿权", {{"普通用户编号"}}, [=](const Values& v) {
            if (set_permission(&app, number(v[0].c_str()), grant)) home("权限已更新。");
            else error = "操作失败，请检查用户编号和保存权限。";
        });
    };
    reader("账号与投稿授权", rows, {
        {'c', "新建账号", [this] { credentials(true); }},
        {'e', "修改账号", [this] {
            form("修改账号 · 留空保留原值", {{"账号编号"}, {"新账号名"}, {"新密码", "8 至 127 字节", "", Password}},
                 [this](const Values& v) {
                if (update_account(&app, number(v[0].c_str()), v[1].c_str(), v[2].c_str())) home("账号已更新。");
                else error = "更新失败，请检查编号、重名、密码长度及文件。";
            });
        }},
        {'+', "授权", [=] { permission(true); }},
        {'-', "撤权", [=] { permission(false); }}
    });
}
} // namespace campus
