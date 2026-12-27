#pragma once

#include <QString>
#include <QStringList>

namespace CardUtils
{

struct AlsaCard {
    QString number;
    QString id;
    QString description;
};

struct PipeWireSink {
    QString name;        // internal pactl name (used for set-default-sink)
    QString description; // human-readable label
};

QList<AlsaCard> parseCards(const QString &procAsoundCards);
QString parseDefaultCard(const QString &asoundrc);
bool saveDefaultCard(const QString &path, const QString &card, QString &error);
bool isPipewireRunning();
QList<PipeWireSink> parsePipewireSinks(const QString &paListSinksOutput);

} // namespace CardUtils
