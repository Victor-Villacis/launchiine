#pragma once

#include "ShelfPage.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// A dialog owns its commands. Bind values when presenting each label so
// optional rows, duplicate names and later library changes cannot shift them.
class MenuActions {
public:
    using Action = std::function<void()>;

    void add(std::string label, Action action, std::string thumbnail = {}) {
        rows.push_back({std::move(label), std::move(action), std::move(thumbnail)});
    }

    size_t size() const { return rows.size(); }
    const std::string &label(size_t index) const { return rows[index].label; }
    const std::string &thumbnail(size_t index) const { return rows[index].thumbnail; }

    // Optional 16:9 preview above at most two buttons. Resource names only,
    // so building menu commands never decodes an image.
    std::string illustration;
    std::shared_ptr<Shelf::Page> shelf;
    bool silent       = false; // ephemeral progress, play feedback on the result only
    bool coverPreview = false; // reserve space for a worker-loaded poster

    // Up to two lines above the buttons. Status text never acts like a button.
    std::string detail, hint;
    Action back;

    // Only compact single-screen switchers opt in. Touch and D-pad dispatch
    // the same bound actions. Ignore simultaneous, stale or invalid edges.
    int32_t leftRow = -1, rightRow = -1;
    int32_t horizontal(bool left, bool right) const {
        if (left == right) return -1;
        const auto row = left ? leftRow : rightRow;
        return row >= 0 && static_cast<size_t>(row) < size() ? row : -1;
    }

    // Keep large libraries accessible by touch and pointer, with no more than
    // six buttons allocated at once. Reopening uses the original row indices.
    using Reopen = std::function<void(MenuActions, int32_t)>;
    MenuActions page(int32_t &selection, const Reopen &reopen) && {
        constexpr size_t perPage = 4;
        if (shelf || rows.size() <= 6) {
            return std::move(*this);
        }
        if (selection < 0 || (size_t) selection >= rows.size()) {
            selection = 0;
        }
        auto all = std::make_shared<MenuActions>(std::move(*this));
        MenuActions view;
        view.silent      = all->silent;
        view.detail      = all->detail;
        view.hint        = all->hint;
        view.back        = all->back;
        const auto page  = selection / perPage;
        const auto first = page * perPage;
        const auto pages = (all->rows.size() + perPage - 1) / perPage;
        selection -= first;
        for (size_t i = first; i < first + perPage && i < all->rows.size(); ++i) {
            view.rows.push_back(all->rows[i]);
        }
        if (page + 1 < pages) {
            view.add("Next   " + std::to_string(page + 2) + " / " + std::to_string(pages),
                     [all, reopen, first] { reopen(std::move(*all), first + perPage); });
        }
        if (page) {
            view.add("Previous   " + std::to_string(page) + " / " + std::to_string(pages),
                     [all, reopen, first] { reopen(std::move(*all), first - perPage); });
        }
        return view;
    }

    std::vector<std::string> labels() const {
        std::vector<std::string> result;
        result.reserve(rows.size());
        for (const auto &row : rows) {
            result.push_back(row.label);
        }
        return result;
    }

    // Consume the whole dialog before invoking a command. The action may
    // immediately open another dialog or queue a keyboard prompt.
    Action take(int32_t index) {
        auto choices = std::exchange(rows, {});
        if (index < 0 || (size_t) index >= choices.size()) {
            return {};
        }
        return std::move(choices[index].action);
    }

private:
    struct Row {
        std::string label;
        Action action;
        std::string thumbnail;
    };
    std::vector<Row> rows;
};
