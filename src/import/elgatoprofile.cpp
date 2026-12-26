// SPDX-License-Identifier: GPL-3.0-or-later
#include "import/elgatoprofile.h"

#include "core/actionregistry.h"
#include "core/convert.h"
#include "core/profilestore.h"
#include "device/deckdevice.h"

using Bridge::text;

ElgatoProfile ElgatoProfile::read(const QString &file, const DeckDevice &deck, const ActionRegistry &registry, ProfileStore &store)
{
    const core::ImportData data = core::import_profiles(text(file), deck.columns(), deck.rows(), deck.dials(), Convert::actions(registry), text(store.directory()));
    const auto counts = [](const rust::Vec<core::Count> &list) {
        QMap<QString, int> counts;
        for (const core::Count &count : list) {
            counts.insert(text(count.name), count.keys);
        }
        return counts;
    };
    ElgatoProfile import;
    import.profiles = Convert::profiles(data.profiles);
    import.keys = data.keys;
    import.outside = data.outside;
    import.foreignPaths = data.foreign_paths;
    import.unsupported = counts(data.unsupported);
    import.plugins = counts(data.plugins);
    import.error = data.ok ? Error::None : data.is_unsafe ? Error::Unsafe : data.is_newer ? Error::Newer : Error::Unreadable;
    import.detail = text(data.detail);
    return import;
}

std::optional<ElgatoProfile::Translation> ElgatoProfile::translate(const QString &uuid, const QJsonObject &settings)
{
    const core::Translation translation = core::translate_action(text(uuid), Bridge::json(settings));
    return translation.action.empty() ? std::nullopt : std::optional(Translation{text(translation.action), Bridge::json(translation.settings)});
}

QString ElgatoProfile::folderName(const QString &pageId)
{
    return text(core::elgato_folder_name(text(pageId)));
}
