#include "cardutils.h"

#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace CardUtils
{

QList<AlsaCard> parseCards(const QString &procAsoundCards)
{
    QList<AlsaCard> result;
    static const QRegularExpression re(QStringLiteral(R"(^\s*(\d+)\s+\[(\S+)\s*\]:\s*(.+)$)"),
                                       QRegularExpression::MultilineOption);
    QRegularExpressionMatchIterator it = re.globalMatch(procAsoundCards);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        result.append(AlsaCard {match.captured(1), match.captured(2), match.captured(3).trimmed()});
    }
    return result;
}

QString parseDefaultCard(const QString &asoundrc)
{
    static const QRegularExpression re(QStringLiteral(R"(^\s*defaults\.pcm\.!card\s+(\S+))"),
                                       QRegularExpression::MultilineOption);
    auto matches = re.globalMatch(asoundrc);
    QString card;
    while (matches.hasNext())
        card = matches.next().captured(1);
    return card;
}

bool saveDefaultCard(const QString &path, const QString &card, QString &error)
{
    QByteArray original;
    QFile input(path);
    if (input.exists()) {
        if (!input.open(QIODevice::ReadOnly)) {
            error = input.errorString();
            return false;
        }
        original = input.readAll();
        if (input.error() != QFileDevice::NoError) {
            error = input.errorString();
            return false;
        }
        input.close();
    }

    // ALSA applies ! overrides in order. Only replace our simple trailing pair,
    // leaving custom expressions, includes, comments and their encoding intact.
    static const QRegularExpression pair(QStringLiteral(
        R"((?m)^defaults\.pcm\.!card ([A-Za-z0-9_-]+)\ndefaults\.ctl\.!card \1\n?\z)"));
    const auto match = pair.match(QString::fromLatin1(original));
    QByteArray updated = original;
    if (match.hasMatch()) {
        if (match.captured(1) == card)
            return true;
        updated.truncate(match.capturedStart());
    }
    if (!updated.isEmpty() && !updated.endsWith('\n'))
        updated += '\n';
    updated += QStringLiteral("defaults.pcm.!card %1\ndefaults.ctl.!card %1\n").arg(card).toUtf8();

    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly) || output.write(updated) != updated.size() || !output.commit()) {
        error = output.errorString();
        return false;
    }
    return true;
}

bool isPipewireRunning()
{
    if (QStandardPaths::findExecutable(QStringLiteral("pactl")).isEmpty())
        return false;
    const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeDir.isEmpty() || !QFile::exists(runtimeDir + QStringLiteral("/pipewire-0")))
        return false;

    QProcess proc;
    proc.start(QStringLiteral("pactl"), {QStringLiteral("info")});
    if (!proc.waitForFinished(2000) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0)
        return false;

    return QString::fromUtf8(proc.readAllStandardOutput()).contains(QStringLiteral("PipeWire"), Qt::CaseInsensitive);
}

QList<PipeWireSink> parsePipewireSinks(const QString &paListSinksOutput)
{
    QList<PipeWireSink> result;
    PipeWireSink current;
    bool inSink = false;

    for (const QString &line : paListSinksOutput.split(u'\n')) {
        if (line.startsWith(QStringLiteral("Sink #"))) {
            if (inSink && !current.name.isEmpty())
                result << current;
            current = {};
            inSink = true;
        } else if (inSink) {
            const QString trimmed = line.trimmed();
            if (trimmed.startsWith(QStringLiteral("Name:")))
                current.name = trimmed.mid(5).trimmed();
            else if (trimmed.startsWith(QStringLiteral("Description:")))
                current.description = trimmed.mid(12).trimmed();
        }
    }
    if (inSink && !current.name.isEmpty())
        result << current;
    return result;
}

} // namespace CardUtils
