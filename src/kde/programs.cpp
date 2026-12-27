// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/programs.h"

#include "kde/installedapps.h"

#include <formatter/Unit.h>
#include <processcore/process_data_model.h>
#include <processcore/processes.h>

#include <QCoreApplication>
#include <QRegularExpression>

#include <algorithm>
#include <csignal>

using namespace Qt::StringLiterals;

Programs::Programs()
    : m_processes(std::make_unique<KSysGuard::Processes>())
{
}

Programs::~Programs() = default;

QString Programs::appOf(const QString &controlGroup)
{
    // See https://systemd.io/DESKTOP_ENVIRONMENTS: app[-<launcher>]-<ID>[@<random>].service or
    // app[-<launcher>]-<ID>-<random>.scope, with dashes in the ID written as \x2d.
    static const QRegularExpression unit(u"/app-(?:(?:flatpak|gnome|KDE|dbus)-)?([^/@]+?)(?:@[^/]*\\.service|\\.service|-[^/-]+\\.scope)(?=/|$)"_s);
    QString id;
    for (const auto &match : unit.globalMatch(controlGroup)) {
        id = match.captured(1); // the innermost
    }
    return id.replace("\\x2d"_L1, "-"_L1);
}

void Programs::measureGpu()
{
    if (m_gpu) {
        return;
    }
    m_gpu = std::make_unique<KSysGuard::ProcessDataModel>(); // measures by itself every two seconds
    m_gpu->setFlatList(true);
    m_gpu->setEnabledAttributes({u"pid"_s, u"gpu_usage"_s, u"gpu_memory"_s});
}

void Programs::update()
{
    struct Gpu {
        double usage = 0;
        double memory = 0;
    };
    QHash<qint64, Gpu> gpu;
    if (m_gpu && m_gpu->columnCount() == 3) {
        const bool inKilobytes = m_gpu->headerData(2, Qt::Horizontal, KSysGuard::ProcessDataModel::Unit).toInt() == KSysGuard::UnitKiloByte;
        for (int row = 0; row < m_gpu->rowCount(); ++row) {
            const auto value = [this, row](int column) {
                return m_gpu->index(row, column).data(KSysGuard::ProcessDataModel::Value);
            };
            gpu.insert(value(0).toLongLong(), {std::max(value(1).toDouble(), 0.0) / 100, std::max(value(2).toDouble(), 0.0) * (inKilobytes ? 1024 : 1)});
        }
    }
    m_processes->updateAllProcesses(0, KSysGuard::Processes::IOStatistics);
    const double processors = std::max(m_processes->numberProcessorCores(), 1L);
    QHash<QString, Program> found;
    QHash<qint64, QString> owners;
    QList<const KSysGuard::Process *> usable;
    const auto &processes = m_processes->getAllProcesses();
    for (const KSysGuard::Process *process : processes) {
        constexpr long KernelThreads = 2;
        if (process->pid() == KernelThreads || process->parentPid() == KernelThreads || process->status() == KSysGuard::Process::Zombie || process->status() == KSysGuard::Process::Ended) {
            continue;
        }
        const QString app = appOf(process->cGroup());
        const QString id = app.isEmpty() ? "process:"_L1 + process->name() : "app:"_L1 + app;
        Program &program = found[id];
        if (program.id.isEmpty()) {
            program.id = id;
            program.isApp = !app.isEmpty();
            program.name = process->name();
            if (program.isApp) {
                auto look = m_looks.constFind(app);
                if (look == m_looks.cend()) {
                    const KService::Ptr service = InstalledApps::service(app);
                    look = m_looks.insert(app, service ? Look{service->name(), service->icon()} : Look{app.section(u'.', -1), {}});
                }
                program.name = look->name;
                program.icon = look->icon;
            }
        }
        program.cpu += std::max(process->userUsage() + process->sysUsage(), 0) / 100.0 / processors;
        program.memory += double(std::max<qint64>(process->memory(), 0)) * 1024;
        program.disk += double(std::max(process->ioCharactersActuallyReadRate(), 0L) + std::max(process->ioCharactersActuallyWrittenRate(), 0L));
        const Gpu used = gpu.value(process->pid());
        program.gpu = std::min(program.gpu + used.usage, 1.0);
        program.gpuMemory += used.memory;
        program.processes.append(process->pid());
        owners.insert(process->pid(), id);
        usable.append(process);
    }
    for (const KSysGuard::Process *process : std::as_const(usable)) {
        const QString id = owners.value(process->pid());
        if (owners.value(process->parentPid()) != id) {
            found[id].roots.append(process->pid());
        }
    }
    // Programs write in bursts. Without looking back, they would come and go all the time.
    QHash<QString, double> disk;
    for (Program &program : found) {
        program.disk = program.disk * 0.4 + m_disk.value(program.id) * 0.6;
        if (program.disk < 1024) {
            program.disk = 0;
        } else {
            disk.insert(program.id, program.disk);
        }
    }
    m_disk = disk;
    m_programs = found.values();
}

const QList<Programs::Program> &Programs::all() const
{
    return m_programs;
}

const Programs::Program *Programs::find(const QString &id) const
{
    const auto it = std::ranges::find(m_programs, id, &Program::id);
    return it == m_programs.end() ? nullptr : &*it;
}

double Programs::totalMemory() const
{
    return double(m_processes->totalPhysicalMemory()) * 1024;
}

bool Programs::mayEnd(const Program &program)
{
    return program.isApp && !program.processes.contains(QCoreApplication::applicationPid());
}

bool Programs::end(const QString &id, bool force)
{
    update(); // the numbers of processes that have ended are used again
    const Program *program = find(id);
    if (!program || !mayEnd(*program)) {
        return false;
    }
    // Apps end their own helpers, and some take it for a crash if those go first.
    const QList<qint64> &targets = force ? program->processes : program->roots;
    return !targets.isEmpty() && std::ranges::all_of(targets, [force](qint64 pid) {
        return pid > 1 && ::kill(pid_t(pid), force ? SIGKILL : SIGTERM) == 0;
    });
}
