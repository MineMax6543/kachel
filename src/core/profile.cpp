// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/profile.h"

#include "bridge/bridge.h"

#include <algorithm>

QString createId()
{
    return Bridge::text(core::create_id());
}

const Page *Profile::page(const QString &id) const
{
    const auto it = std::ranges::find(pages, id, &Page::id);
    return it == pages.end() ? nullptr : &*it;
}

QStringList Profile::pageOrder() const
{
    QStringList order;
    for (const Page &page : pages) {
        if (!page.isFolder()) {
            order.append(page.id);
        }
    }
    return order;
}
