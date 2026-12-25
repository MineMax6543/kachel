// SPDX-License-Identifier: GPL-3.0-or-later
#include "import/elgatoprofile.h"

#include "core/actionregistry.h"
#include "core/coreactions.h"
#include "core/profilestore.h"
#include "import/ziparchive.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeySequence>
#include <QRegularExpression>
#include <QUuid>

#include <algorithm>

using namespace Qt::StringLiterals;

// Elgato does not document this format. It was worked out from files made by the versions 4 to 7
// of its app; see docs/profile-format.md.

namespace
{
constexpr qint64 MaxTotalSize = 512 * 1024 * 1024;
constexpr QLatin1StringView BuiltIn{"com.elgato.streamdeck."};
constexpr int NoKey = 0x1ffffff; ///< the value of Qt::Key_unknown that Elgato's app writes

using Files = QHash<QString, QByteArray>; ///< by path, folders in lower case

QJsonObject parse(const QByteArray &data)
{
    return QJsonDocument::fromJson(data.startsWith("\xef\xbb\xbf") ? data.sliced(3) : data).object();
}

QString normalId(const QString &id)
{
    const QUuid uuid = QUuid::fromString(id);
    return uuid.isNull() ? QString() : uuid.toString(QUuid::WithoutBraces);
}

QString shortcut(const QJsonArray &hotkeys)
{
    // There can be several, but the app only ever fills the first.
    for (const QJsonValue &value : hotkeys) {
        const QJsonObject hotkey = value.toObject();
        Qt::KeyboardModifiers modifiers;
        modifiers.setFlag(Qt::ShiftModifier, hotkey["KeyShift"_L1].toBool());
        modifiers.setFlag(Qt::ControlModifier, hotkey["KeyCtrl"_L1].toBool());
        modifiers.setFlag(Qt::AltModifier, hotkey["KeyOption"_L1].toBool());
        modifiers.setFlag(Qt::MetaModifier, hotkey["KeyCmd"_L1].toBool());
        const int key = hotkey["QTKeyCode"_L1].toInt(NoKey);
        if (key <= 0 || key == NoKey || key == Qt::Key_unknown) {
            continue;
        }
        const int windowsKey = hotkey["VKeyCode"_L1].toInt();
        if (key < 0x80 && windowsKey >= 0x60 && windowsKey <= 0x6f) {
            modifiers.setFlag(Qt::KeypadModifier);
        }
        return QKeySequence(QKeyCombination(modifiers, Qt::Key(key))).toString(QKeySequence::PortableText);
    }
    return {};
}

QJsonObject media(QLatin1StringView command)
{
    return {{u"command"_s, QString(command)}};
}

KeyAppearance appearanceOf(const QJsonObject &state)
{
    KeyAppearance look;
    look.title = state["Title"_L1].toString();
    TitleStyle &style = look.style;
    const QString alignment = state["TitleAlignment"_L1].toString();
    if (alignment == "top"_L1) {
        style.alignment = TitleStyle::Alignment::Top;
    } else if (alignment == "middle"_L1) {
        style.alignment = TitleStyle::Alignment::Middle;
    }
    if (const QColor color = QColor::fromString(state["TitleColor"_L1].toString()); color.isValid()) {
        style.color = color;
    }
    // Version 1 wrote everything as text and under other names.
    style.visible = state["ShowTitle"_L1].toBool(true) && state["TitleShow"_L1].toString() != "hide"_L1;
    style.underline = state["FontUnderline"_L1].toBool() || state["FUnderline"_L1].toString() == "on"_L1;
    const int size = state["FontSize"_L1].toInt(state["FSize"_L1].toString().toInt());
    if (size > 0) {
        style.size = std::clamp(size, 6, 36);
    }
    style.family = state["FontFamily"_L1].toString(state["FFamily"_L1].toString());
    const QString fontStyle = state["FontStyle"_L1].toString(state["FStyle"_L1].toString());
    style.bold = fontStyle.contains("Bold"_L1, Qt::CaseInsensitive);
    style.italic = fontStyle.contains("Italic"_L1, Qt::CaseInsensitive) || fontStyle.contains("Oblique"_L1, Qt::CaseInsensitive);
    return look;
}

/** Translates one profile, which is a folder with a manifest and more folders for its pages. */
class Reader
{
public:
    Reader(ElgatoProfile &result, const Files &files, QSize size, const ActionRegistry &registry, ProfileStore &store)
        : m_result(result)
        , m_files(files)
        , m_size(size)
        , m_registry(registry)
        , m_store(store)
    {
    }

    bool read(const QString &folder)
    {
        const QJsonObject manifest = parse(m_files.value(folder + "/manifest.json"_L1));
        const QString id = normalId(folder.section(u'/', -1).chopped(10));
        const bool withPages = manifest["Pages"_L1].isObject();
        if (!withPages && !manifest["Actions"_L1].isObject()) {
            return false;
        }
        m_profile.id = id.isEmpty() ? createId() : id;
        m_profile.name = manifest["Name"_L1].toString().trimmed();
        for (auto it = m_files.begin(); it != m_files.end(); ++it) {
            const QStringList path = it.key().sliced(it.key().startsWith(folder + u'/') ? folder.size() + 1 : 0).split(u'/');
            if (it.key().startsWith(folder + u'/') && path.size() >= 3 && path.last() == "manifest.json"_L1 && path.at(path.size() - 3) == "profiles"_L1) {
                QString name = path.at(path.size() - 2);
                if (name.endsWith(".sdprofile"_L1)) {
                    name.chop(10);
                }
                m_pages.insert(name, it.key().chopped(14));
            }
        }

        if (withPages) {
            const QJsonObject pages = manifest["Pages"_L1].toObject();
            const QJsonArray order = pages["Pages"_L1].toArray();
            for (const QJsonValue &page : order) {
                addPage(page.toString(), {});
            }
            if (m_profile.pages.isEmpty()) {
                addPage(pages["Default"_L1].toString(), {});
            }
        } else {
            addPage(folder, manifest, {});
        }
        if (m_profile.pageOrder().isEmpty()) {
            m_profile.pages.prepend(Page::create());
        }
        m_result.profiles.append(m_profile);
        return true;
    }

private:
    /** Returns the ID of the new page, which is empty if there is none with this ID. */
    QString addPage(const QString &elgatoId, const QString &parent)
    {
        const QString id = normalId(elgatoId);
        QString folder = m_pages.value(id);
        if (folder.isEmpty() && !id.isEmpty()) {
            folder = m_pages.value(ElgatoProfile::folderName(id).toLower());
        }
        if (folder.isEmpty() || m_known.contains(folder)) {
            return m_known.value(folder);
        }
        return addPage(folder, parse(m_files.value(folder + "/manifest.json"_L1)), parent);
    }

    QString addPage(const QString &folder, const QJsonObject &manifest, const QString &parent)
    {
        const Page page = Page::create(parent);
        m_known.insert(folder, page.id);
        // Other pages follow below, so this one can only be found again by its ID.
        m_profile.pages.append(page);
        QJsonObject actions = manifest["Actions"_L1].toObject();
        const QJsonArray controllers = manifest["Controllers"_L1].toArray();
        for (const QJsonValue &controller : controllers) {
            if (controller["Type"_L1].toString() == "Keypad"_L1) {
                actions = controller["Actions"_L1].toObject();
            }
        }
        QString next;
        for (auto it = actions.begin(); it != actions.end(); ++it) {
            const int column = it.key().section(u',', 0, 0).toInt();
            const int row = it.key().section(u',', 1, 1).toInt();
            const QJsonObject action = it.value().toObject();
            if (column < 0 || row < 0 || column >= m_size.width() || row >= m_size.height()) {
                ++m_result.outside;
                continue;
            }
            const ActionInstance instance = translate(action, folder, it.key(), page.id);
            m_profile.page(page.id)->keys.insert(row * m_size.width() + column, instance);
            ++m_result.keys;
            if (action["UUID"_L1].toString() == "com.elgato.streamdeck.page.next"_L1) {
                next = action["Settings"_L1]["ProfileUUID"_L1].toString();
            }
        }
        if (!parent.isEmpty()) {
            // Without a way back, the folder would be a trap.
            QMap<int, ActionInstance> &keys = m_profile.page(page.id)->keys;
            const bool hasBack = std::ranges::any_of(keys, [](const ActionInstance &key) {
                return key.action == CoreActions::Back;
            });
            if (!hasBack) {
                keys.insert(0, create(CoreActions::Back));
            }
        }
        if (!next.isEmpty()) {
            addPage(next, parent); // version 1 has no list of pages
        }
        return page.id;
    }

    ActionInstance create(const QString &action) const
    {
        const ActionRegistry::Entry *entry = m_registry.find(action);
        ActionDefinition unknown;
        unknown.uuid = action;
        return ActionInstance::create(entry ? entry->definition : unknown);
    }

    ActionInstance translate(const QJsonObject &action, const QString &folder, const QString &position, const QString &page)
    {
        const QString uuid = action["UUID"_L1].toString();
        const QJsonObject settings = action["Settings"_L1].toObject();
        const auto translation = ElgatoProfile::translate(uuid, settings);
        ActionInstance instance = create(translation ? translation->action : uuid);
        instance.settings = translation ? translation->settings : settings;
        instance.resources = action["Resources"_L1].toObject();
        static const QRegularExpression foreign(u"^([A-Za-z]:|\\\\\\\\|/Applications/|/System/|/Users/)"_s);
        m_result.foreignPaths += foreign.match(instance.settings.value("path"_L1).toString()).hasMatch();
        if (uuid == "com.elgato.streamdeck.profile.openchild"_L1) {
            QString child = addPage(settings["ProfileUUID"_L1].toString(), page);
            if (child.isEmpty()) {
                Page empty = Page::create(page);
                empty.keys.insert(0, create(CoreActions::Back));
                child = empty.id;
                m_profile.pages.append(empty);
            }
            instance.settings = {{CoreActions::FolderPage, child}};
        }
        if (!m_registry.find(instance.action)) {
            const bool builtIn = uuid.startsWith(BuiltIn);
            QString name = builtIn ? QString() : action["Plugin"_L1]["Name"_L1].toString();
            if (name.isEmpty()) {
                name = action["Name"_L1].toString();
            }
            ++(builtIn ? m_result.unsupported : m_result.plugins)[name.isEmpty() ? uuid : name.simplified()];
            if (const QJsonValue steps = action["Actions"_L1]; steps.isArray()) {
                instance.settings.insert(u"Actions"_s, steps); // of a multi action, for later
            }
        }

        const QJsonArray states = action["States"_L1].toArray();
        for (qsizetype i = 0; i < states.size() && i < 16; ++i) {
            const QJsonObject state = states[i].toObject();
            if (i >= instance.appearance.size()) {
                // Several states of an action of ours that has only one, such as of a folder.
                if (m_registry.find(instance.action)) {
                    break;
                }
                instance.appearance.append(KeyAppearance());
            }
            if (state.contains("TitleAlignment"_L1)) {
                instance.appearance[i] = appearanceOf(state);
            } else {
                instance.appearance[i].title = state["Title"_L1].toString();
            }
            instance.appearance[i].image = image(state["Image"_L1].toString(), folder, position);
        }
        instance.state = std::clamp(action["State"_L1].toInt(), 0, int(instance.appearance.size()) - 1);
        return instance;
    }

    QString image(const QString &name, const QString &folder, const QString &position)
    {
        if (name.isEmpty()) {
            return {};
        }
        QString path = folder + u'/' + name.toLower();
        if (!m_files.contains(path)) {
            path = "%1/%2/customimages/%3"_L1.arg(folder, position, name.toLower()); // version 1
        }
        const QByteArray data = m_files.value(path);
        return data.isEmpty() ? QString() : m_store.importImage(data, QFileInfo(name).suffix());
    }

    ElgatoProfile &m_result;
    const Files &m_files;
    const QSize m_size;
    const ActionRegistry &m_registry;
    ProfileStore &m_store;
    Profile m_profile;
    QHash<QString, QString> m_pages; ///< folders of pages by their name
    QHash<QString, QString> m_known; ///< IDs of the translated pages by folder
};
}

QString ElgatoProfile::folderName(const QString &pageId)
{
    // The 128 bits of the ID and two zeros, five at a time, in base 32 with W for V and V for U.
    const QByteArray bytes = QUuid::fromString(pageId).toRfc4122();
    QString name;
    quint32 buffer = 0;
    int bits = 0;
    const auto put = [&name](quint32 value) {
        const QChar digit = value < 10 ? QChar(u'0' + value) : QChar(u'A' + value - 10);
        name += digit == u'V' ? u'W' : digit == u'U' ? u'V' : digit;
    };
    for (const char byte : bytes) {
        buffer = (buffer << 8) | quint8(byte);
        bits += 8;
        while (bits >= 5) {
            bits -= 5;
            put((buffer >> bits) & 31);
        }
    }
    put((buffer << (5 - bits)) & 31);
    return name + u'Z';
}

std::optional<ElgatoProfile::Translation> ElgatoProfile::translate(const QString &uuid, const QJsonObject &settings)
{
    if (!uuid.startsWith(BuiltIn)) {
        return std::nullopt;
    }
    const QString name = uuid.sliced(BuiltIn.size());
    const auto choice = [&settings](const auto &options) {
        const int index = settings["actionIdx"_L1].toInt();
        return options[std::clamp<int>(index, 0, std::size(options) - 1)];
    };
    if (name == "system.hotkey"_L1) {
        return Translation{u"kachel.hotkey"_s, {{u"keys"_s, shortcut(settings["Hotkeys"_L1].toArray())}}};
    }
    if (name == "system.text"_L1) {
        return Translation{u"kachel.text"_s, {{u"text"_s, settings["pastedText"_L1]}, {u"enter"_s, settings["isSendingEnter"_L1].toBool()}}};
    }
    if (name == "system.website"_L1) {
        return Translation{u"kachel.website"_s, {{u"url"_s, settings["path"_L1]}}};
    }
    if (name == "system.open"_L1) {
        QString path = settings["path"_L1].toString();
        if (path.size() > 1 && path.startsWith(u'"') && path.endsWith(u'"')) {
            path = path.sliced(1).chopped(1);
        }
        return Translation{u"kachel.open"_s, {{u"path"_s, path}}};
    }
    if (name == "system.multimedia"_L1) {
        const Translation options[] = {
            {u"kachel.media"_s, media("previous"_L1)},
            {u"kachel.media"_s, media("playpause"_L1)},
            {u"kachel.media"_s, media("next"_L1)},
            {u"kachel.media"_s, media("stop"_L1)},
            {u"kachel.volume"_s, media("mute"_L1)},
            {u"kachel.volume"_s, media("up"_L1)},
            {u"kachel.volume"_s, media("down"_L1)},
        };
        return choice(options);
    }
    if (name == "system.keybrightness"_L1) {
        const auto brightness = [](QLatin1StringView mode, int value) {
            return Translation{u"kachel.brightness"_s, {{u"mode"_s, QString(mode)}, {u"value"_s, value}}};
        };
        const Translation options[] = {
            brightness("increase"_L1, 10),
            brightness("decrease"_L1, 10),
            brightness("set"_L1, 100),
            brightness("set"_L1, 75),
            brightness("set"_L1, 50),
            brightness("set"_L1, 25),
            brightness("set"_L1, 5),
        };
        return choice(options);
    }
    if (name == "page.next"_L1) {
        return Translation{u"kachel.page.next"_s, {}};
    }
    if (name == "page.previous"_L1) {
        return Translation{u"kachel.page.previous"_s, {}};
    }
    if (name == "profile.rotate"_L1) {
        // Imported profiles keep their ID, so this works once the other profile is there as well.
        return Translation{u"kachel.profile.switch"_s, {{u"profile"_s, normalId(settings["ProfileUUID"_L1].toString())}}};
    }
    if (name == "profile.openchild"_L1) {
        return Translation{CoreActions::Folder, {}};
    }
    if (name == "profile.backtoparent"_L1) {
        return Translation{CoreActions::Back, {}};
    }
    return std::nullopt;
}

ElgatoProfile ElgatoProfile::read(const QString &file, QSize size, const ActionRegistry &registry, ProfileStore &store)
{
    ElgatoProfile result;
    Files files;
    const ZipArchive::Result status = ZipArchive::read(file, MaxTotalSize, &result.detail, [&files](const ZipArchive::Entry &entry, const ZipArchive::Read &read) {
        QByteArray data;
        while (true) {
            const QByteArray more = read(256 * 1024);
            if (more.isEmpty()) {
                break;
            }
            data += more;
        }
        files.insert(entry.path.join(u'/').toLower(), data);
        return true;
    });
    if (status != ZipArchive::Result::Done) {
        result.error = status == ZipArchive::Result::Unsafe ? Error::Unsafe : Error::Unreadable;
        return result;
    }

    QStringList folders;
    for (auto it = files.keyBegin(); it != files.keyEnd(); ++it) {
        // The pages of version 1 have the same ending, but lie inside of a profile.
        if (it->endsWith(".sdprofile/manifest.json"_L1) && it->count(".sdprofile/"_L1) == 1) {
            folders.append(it->chopped(14));
        }
    }
    folders.sort();
    for (const QString &folder : std::as_const(folders)) {
        Reader reader(result, files, size, registry, store);
        if (!reader.read(folder)) {
            result.detail = u"Not understood: "_s + folder;
        }
    }
    if (!result.profiles.isEmpty()) {
        result.error = Error::None;
    }
    return result;
}
