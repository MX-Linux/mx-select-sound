#include <QTest>
#include <QTemporaryDir>
#include "cardutils.h"

class TestParsing : public QObject
{
    Q_OBJECT

private slots:
    void parseCards_empty();
    void parseCards_single();
    void parseCards_multiple();
    void parseCards_skipsDescriptionLines();
    void saveDefaultCard();
    void saveDefaultCard_preservesCustomPairs();
    void parseDefaultCard_found();
    void parseDefaultCard_notFound();
    void parseDefaultCard_returnsLast();
    void parseDefaultCard_ignoresCtl();
    void parseDefaultCard_toleratesLeadingWhitespace();
    void parsePipewireSinks_empty();
    void parsePipewireSinks_single();
    void parsePipewireSinks_multiple();
    void parsePipewireSinks_missingDescription();
    void parsePipewireSinks_skipsNamelessBlocks();
};

void TestParsing::parseCards_empty()
{
    QVERIFY(CardUtils::parseCards(QString()).isEmpty());
    QVERIFY(CardUtils::parseCards(QStringLiteral("no cards here\n")).isEmpty());
}

void TestParsing::parseCards_single()
{
    const QString input = QStringLiteral(
        " 0 [PCH            ]: HDA-Intel - HDA Intel PCH\n"
        "                      HDA Intel PCH at 0xf7220000 irq 44\n");
    const auto result = CardUtils::parseCards(input);
    QCOMPARE(result.size(), 1);
    QCOMPARE(result.at(0).number, QStringLiteral("0"));
    QCOMPARE(result.at(0).id, QStringLiteral("PCH"));
    QCOMPARE(result.at(0).description, QStringLiteral("HDA-Intel - HDA Intel PCH"));
}

void TestParsing::parseCards_multiple()
{
    const QString input = QStringLiteral(
        " 0 [PCH            ]: HDA-Intel - HDA Intel PCH\n"
        "                      HDA Intel PCH at 0xf7220000 irq 44\n"
        " 2 [NVidia         ]: HDA-Intel - HDA NVidia\n"
        "                      HDA NVidia at 0xf7080000 irq 17\n");
    const auto result = CardUtils::parseCards(input);
    QCOMPARE(result.size(), 2);
    QCOMPARE(result.at(0).number, QStringLiteral("0"));
    QCOMPARE(result.at(0).id, QStringLiteral("PCH"));
    QCOMPARE(result.at(0).description, QStringLiteral("HDA-Intel - HDA Intel PCH"));
    QCOMPARE(result.at(1).number, QStringLiteral("2"));
    QCOMPARE(result.at(1).id, QStringLiteral("NVidia"));
    QCOMPARE(result.at(1).description, QStringLiteral("HDA-Intel - HDA NVidia"));
}

void TestParsing::parseCards_skipsDescriptionLines()
{
    const QString input = QStringLiteral(
        " 0 [USB            ]: USB-Audio - USB Audio Device\n"
        "                      Generic USB Audio Device at usb-0000:00:14.0-1\n");
    QCOMPARE(CardUtils::parseCards(input).size(), 1);
}

void TestParsing::parseDefaultCard_found()
{
    const QString input = QStringLiteral(
        "defaults.pcm.!card PCH\n"
        "defaults.ctl.!card PCH\n");
    QCOMPARE(CardUtils::parseDefaultCard(input), QStringLiteral("PCH"));
}

void TestParsing::parseDefaultCard_notFound()
{
    QVERIFY(CardUtils::parseDefaultCard(QString()).isEmpty());
    QVERIFY(CardUtils::parseDefaultCard(QStringLiteral("# empty\n")).isEmpty());
}

void TestParsing::parseDefaultCard_returnsLast()
{
    const QString input = QStringLiteral(
        "defaults.pcm.!card PCH\n"
        "defaults.pcm.!card NVidia\n");
    QCOMPARE(CardUtils::parseDefaultCard(input), QStringLiteral("NVidia"));
}

void TestParsing::saveDefaultCard()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile file(dir.filePath(".asoundrc"));
    QString error;
    QVERIFY(CardUtils::saveDefaultCard(file.fileName(), "PCH", error));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("defaults.pcm.!card PCH\ndefaults.ctl.!card PCH\n"));
    file.close();

    const QByteArray custom("defaults.pcm.!card PCH # keep\r\npcm.custom { type null }\n# \xff");
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(custom), custom.size());
    file.close();
    for (const auto &card : {"PCH", "USB", "USB"})
        QVERIFY(CardUtils::saveDefaultCard(file.fileName(), card, error));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto saved = file.readAll();
    QCOMPARE(saved, custom + "\ndefaults.pcm.!card USB\ndefaults.ctl.!card USB\n");
    QCOMPARE(CardUtils::parseDefaultCard(QString::fromLatin1(saved)), QStringLiteral("USB"));
    QVERIFY(!CardUtils::saveDefaultCard(dir.path(), "PCH", error));
    QVERIFY(!error.isEmpty());
}

void TestParsing::saveDefaultCard_preservesCustomPairs()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile file(dir.filePath(".asoundrc"));
    // A matched pair followed by an include and a trailing split configuration
    // are both user settings. Only our own trailing pair may be replaced.
    const QByteArray original("defaults.pcm.!card HDMI\ndefaults.ctl.!card HDMI\n"
                              "<custom.conf>\n"
                              "defaults.pcm.!card Headset\ndefaults.ctl.!card PCH\n");
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(original), original.size());
    file.close();

    QString error;
    QVERIFY2(CardUtils::saveDefaultCard(file.fileName(), "USB_1", error), qPrintable(error));
    QVERIFY2(CardUtils::saveDefaultCard(file.fileName(), "HDMI", error), qPrintable(error));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), original + "defaults.pcm.!card HDMI\ndefaults.ctl.!card HDMI\n");
}

void TestParsing::parseDefaultCard_ignoresCtl()
{
    QVERIFY(CardUtils::parseDefaultCard(QStringLiteral("defaults.ctl.!card PCH\n")).isEmpty());
}

void TestParsing::parseDefaultCard_toleratesLeadingWhitespace()
{
    QCOMPARE(CardUtils::parseDefaultCard(QStringLiteral("  defaults.pcm.!card NVidia\n")),
             QStringLiteral("NVidia"));
}

void TestParsing::parsePipewireSinks_empty()
{
    QVERIFY(CardUtils::parsePipewireSinks(QString()).isEmpty());
    QVERIFY(CardUtils::parsePipewireSinks(QStringLiteral("no sinks here\n")).isEmpty());
}

void TestParsing::parsePipewireSinks_single()
{
    const QString input = QStringLiteral(
        "Sink #47\n"
        "\tState: IDLE\n"
        "\tName: alsa_output.pci-0000_00_1f.3.analog-stereo\n"
        "\tDescription: Built-in Audio Analog Stereo\n"
        "\tDriver: PipeWire\n");
    const auto result = CardUtils::parsePipewireSinks(input);
    QCOMPARE(result.size(), 1);
    QCOMPARE(result.at(0).name, QStringLiteral("alsa_output.pci-0000_00_1f.3.analog-stereo"));
    QCOMPARE(result.at(0).description, QStringLiteral("Built-in Audio Analog Stereo"));
}

void TestParsing::parsePipewireSinks_multiple()
{
    const QString input = QStringLiteral(
        "Sink #47\n"
        "\tState: IDLE\n"
        "\tName: alsa_output.pci-0000_00_1f.3.analog-stereo\n"
        "\tDescription: Built-in Audio Analog Stereo\n"
        "Sink #52\n"
        "\tState: SUSPENDED\n"
        "\tName: alsa_output.pci-0000_01_00.1.hdmi-stereo\n"
        "\tDescription: HDMI / DisplayPort Output\n");
    const auto result = CardUtils::parsePipewireSinks(input);
    QCOMPARE(result.size(), 2);
    QCOMPARE(result.at(0).name, QStringLiteral("alsa_output.pci-0000_00_1f.3.analog-stereo"));
    QCOMPARE(result.at(0).description, QStringLiteral("Built-in Audio Analog Stereo"));
    QCOMPARE(result.at(1).name, QStringLiteral("alsa_output.pci-0000_01_00.1.hdmi-stereo"));
    QCOMPARE(result.at(1).description, QStringLiteral("HDMI / DisplayPort Output"));
}

void TestParsing::parsePipewireSinks_missingDescription()
{
    const QString input = QStringLiteral(
        "Sink #47\n"
        "\tName: alsa_output.pci-0000_00_1f.3.analog-stereo\n");
    const auto result = CardUtils::parsePipewireSinks(input);
    QCOMPARE(result.size(), 1);
    QCOMPARE(result.at(0).name, QStringLiteral("alsa_output.pci-0000_00_1f.3.analog-stereo"));
    QVERIFY(result.at(0).description.isEmpty());
}

void TestParsing::parsePipewireSinks_skipsNamelessBlocks()
{
    const auto sinks = CardUtils::parsePipewireSinks(QStringLiteral(
        "Name: preamble\n"
        "Sink #2\n  Name: speakers\n  Description: Speakers\n"
        "Sink #3\n  Description: Unavailable\n"
        "Sink #4\n  Name: headphones\n"
        "Sink #5\n  Name:   \n"));
    QCOMPARE(sinks.size(), 2);
    QCOMPARE(sinks.at(0).name, QStringLiteral("speakers"));
    QCOMPARE(sinks.at(0).description, QStringLiteral("Speakers"));
    QCOMPARE(sinks.at(1).name, QStringLiteral("headphones"));
    QVERIFY(sinks.at(1).description.isEmpty());
}

QTEST_MAIN(TestParsing)
#include "test_parsing.moc"
