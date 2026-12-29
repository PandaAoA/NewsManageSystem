#pragma once
#include <ftxui/component/component.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/string.hpp>
#include <ftxui/screen/terminal.hpp>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

extern "C" {
#include "workflow.h"
#include "comment.h"
#include "query.h"
#include "settings.h"
#include "storage.h"
}

namespace campus {
using std::string;
using std::to_string;
using std::vector;
using ftxui::Element;
using ftxui::Elements;
using ftxui::Component;
using Action = std::function<void()>;
using Values = vector<string>;

enum FieldType { Single, Password, Body };
struct Field {
    string label;
    string hint = "";
    string initial = "";
    FieldType type = Single;
};
struct Command {
    char key;
    string name;
    Action run;
};

inline ftxui::Decorator ink(ftxui::Color color) {
    if (std::getenv("NO_COLOR")) return ftxui::nothing;
    return ftxui::color(color);
}

Element highlight(const string& input, const string& key);
Element heading(const string& title, const string& subtitle = "");

// UI 只借用业务状态。切换页面时替换组件，筛选条件与页码保留到切换列表。
struct UI {
    App& app;
    explicit UI(App& a) : app(a), order(a.settings) {}
    View view = PUBLIC_FEED;
    Settings order;
    NewsFilter filter{};
    int page = 0, cursor = 0;
    bool quit = false;
    Component current;
    Action after_draw;
    string error;

    void show(Component component, Action paint = {});
    void home(string notice = "");
    void reset(View target);
    vector<Command> menu();
    void form(string title, vector<Field> fields, std::function<void(const Values&)> save);
    void credentials(bool create);
    void compose(int id = 0);
    void accounts();
    void categories();
    void sort_form(bool defaults);
    void search();
    void detail(int id);
    Action article_image(const News& news, Elements& rows, vector<Command>& actions);
    void confirm_move(int id, bool restoring);
    void reader(string title, Elements content, vector<Command> actions = {}, Action paint = {});
    void distribution();
    void statistics();
    void trend();
};
} // namespace campus
