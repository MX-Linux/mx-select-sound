/**********************************************************************
 *  mainwindow.cpp
 **********************************************************************
 * Copyright (C) 2015-2026 MX Authors
 *
 * Authors: Adrian
 *          MX Linux <http://mxlinux.org>
 *
 * This file is part of mx-select-sound.
 *
 * mx-select-sound is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * mx-select-sound is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with mx-select-sound.  If not, see <http://www.gnu.org/licenses/>.
 **********************************************************************/
#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>

#include "about.h"
#include "cardutils.h"

#ifndef VERSION
    #define VERSION "?.?.?.?"
#endif

namespace
{
constexpr int CardNumberRole = Qt::UserRole + 1;
}

MainWindow::MainWindow(QWidget *parent)
    : QDialog(parent),
      ui(new Ui::MainWindow)
{
    qDebug().noquote() << QCoreApplication::applicationName() << "version:" << VERSION;
    ui->setupUi(this);
    setConnections();
    setWindowFlags(Qt::Window); // for the close, min and max buttons
    if (ui->pushApply->icon().isNull()) {
        ui->pushApply->setIcon(QIcon(":/icons/dialog-ok.svg"));
    }
    setWindowTitle(tr("MX Select Sound"));

    m_pipewire = CardUtils::isPipewireRunning();
    updateAudioSystemLabels();
    updateTestButton();
    adjustSize();
}

MainWindow::~MainWindow()
{
    if (m_testProc) {
        m_testProc->disconnect();
        if (m_testProc->state() != QProcess::NotRunning) {
            m_testProc->kill();
            m_testProc->waitForFinished();
        }
    }
    delete ui;
}

void MainWindow::updateAudioSystemLabels()
{
    if (m_pipewire) {
        qDebug() << "Audio system: PipeWire";
        ui->label->setText(tr("<html><head/><body><p>If your computer has more than one audio output, "
                              "you can use this application to select the default. "
                              "Audio system: <b>PipeWire</b><br/></p></body></html>"));
        ui->label1->setText(tr("<html><head/><body><p>Your current default audio device is:</p></body></html>"));
        ui->label_2->setText(tr("<html><head/><body><p>Select another audio device if necessary:</p></body></html>"));
    } else {
        qDebug() << "Audio system: ALSA";
        ui->label->setText(tr("<html><head/><body><p>If your computer has more than one sound card, "
                              "you can use this application to select the one to be default. "
                              "<br/></p></body></html>"));
        ui->label1->setText(tr("<html><head/><body><p>Your current default sound card is:</p></body></html>"));
        ui->label_2->setText(tr("<html><head/><body><p>Select another sound card if necessary:</p></body></html>"));
    }
}

// Get the list of sound cards
QStringList MainWindow::listCards()
{
    if (m_pipewire) {
        QProcess proc;
        // parsePipewireSinks expects the English field names from pactl.
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
        proc.setProcessEnvironment(env);
        proc.start(QStringLiteral("pactl"), {QStringLiteral("list"), QStringLiteral("sinks")});
        if (!proc.waitForFinished(5000) || proc.exitCode() != 0) {
            qDebug() << "Could not query PipeWire audio devices; falling back to ALSA";
            m_pipewire = false;
            updateAudioSystemLabels();
        } else {
            const auto sinks = CardUtils::parsePipewireSinks(QString::fromUtf8(proc.readAllStandardOutput()));
            if (sinks.isEmpty()) {
                QMessageBox::critical(this, tr("MX Select Sound"), tr("No audio devices were found."));
                return {};
            }
            QStringList baseLabels;
            for (const auto &sink : sinks) {
                baseLabels << (sink.description.isEmpty() ? sink.name : sink.description);
            }

            QStringList descriptions;
            for (int i = 0; i < sinks.size(); i++) {
                QString label = baseLabels.at(i);
                if (baseLabels.count(label) > 1)
                    label = QStringLiteral("%1 (%2)").arg(label, sinks.at(i).name);
                ui->comboBox->addItem(label, sinks.at(i).name);
                descriptions << label;
            }
            return descriptions;
        }
    }

    QStringList card_list;
    QFile file(QStringLiteral("/proc/asound/cards"));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream stream(&file);
        const auto cards = CardUtils::parseCards(stream.readAll());
        for (const auto &card : cards) {
            const QString label = card.id + QStringLiteral(": ") + card.description;
            card_list << label;
            ui->comboBox->addItem(label, card.id);
            ui->comboBox->setItemData(ui->comboBox->count() - 1, card.number, CardNumberRole);
        }
    }
    if (card_list.isEmpty()) {
        QMessageBox::critical(this, tr("MX Select Sound"), tr("No sound cards/devices were found."));
    }
    return card_list;
}

// Get default card
QString MainWindow::getDefault()
{
    m_defaultDevice.clear();
    if (m_pipewire) {
        QProcess proc;
        proc.start(QStringLiteral("pactl"), {QStringLiteral("get-default-sink")});
        if (proc.waitForFinished(2000) && proc.exitCode() == 0) {
            const QString defaultName = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
            for (int i = 0; i < ui->comboBox->count(); i++) {
                if (ui->comboBox->itemData(i).toString() == defaultName) {
                    ui->comboBox->setCurrentIndex(i);
                    const QString desc = ui->comboBox->itemText(i);
                    qDebug() << "Default audio device:" << desc;
                    m_defaultDevice = defaultName;
                    updateTestButton();
                    ui->labelCurrent->setText(desc);
                    return desc;
                }
            }
        }
        qDebug() << "Default audio device: none";
        updateTestButton();
        ui->labelCurrent->setText(tr("none"));
        return tr("none");
    }

    QString default_card = tr("none");

    QFile asoundrc(QDir::homePath() + QStringLiteral("/.asoundrc"));
    if (asoundrc.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream stream(&asoundrc);
        const QString prev_card = CardUtils::parseDefaultCard(stream.readAll());
        int index = ui->comboBox->findData(prev_card, CardNumberRole);
        if (index < 0) {
            index = ui->comboBox->findData(prev_card);
        }
        if (index >= 0) {
            ui->comboBox->setCurrentIndex(index);
            default_card = ui->comboBox->currentData().toString();
            m_defaultDevice = default_card;
        }
    }

    qDebug() << "Default sound card:" << default_card;
    updateTestButton();
    ui->labelCurrent->setText(default_card);
    return default_card;
}

void MainWindow::setConnections()
{
    connect(ui->pushApply, &QPushButton::clicked, this, &MainWindow::pushApply_clicked);
    connect(ui->pushAbout, &QPushButton::clicked, this, &MainWindow::pushAbout_clicked);
    connect(ui->pushHelp, &QPushButton::clicked, this, &MainWindow::pushHelp_clicked);
    connect(ui->pushTest, &QPushButton::clicked, this, &MainWindow::pushTest_clicked);
}

void MainWindow::pushApply_clicked()
{
    if (m_pipewire) {
        const QString name = ui->comboBox->currentData().toString();
        QProcess proc;
        proc.start(QStringLiteral("pactl"), {QStringLiteral("set-default-sink"), name});
        const bool finished = proc.waitForFinished(2000);
        if (!finished) {
            proc.kill();
            proc.waitForFinished(1000);
        }
        if (!finished || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
            const QString error = QString::fromUtf8(proc.readAllStandardError()).trimmed();
            const QString message = !finished ? tr("Could not set default audio device: command timed out.")
                : error.isEmpty() ? tr("Could not set default audio device.")
                                  : tr("Could not set default audio device:\n%1").arg(error);
            QMessageBox::critical(this, tr("MX Select Sound"), message);
            return;
        }
        getDefault();
        return;
    }

    const QString selected = ui->comboBox->currentData().toString();
    QString error;
    if (!CardUtils::saveDefaultCard(QDir::homePath() + QStringLiteral("/.asoundrc"), selected, error)) {
        QMessageBox::critical(this, tr("MX Select Sound"),
                              tr("Could not set default sound card:\n%1").arg(error));
        return;
    }
    getDefault();
}

void MainWindow::pushAbout_clicked()
{
    displayAboutMsgBox(
        tr("About MX Select Sound"),
        "<p align=\"center\"><b><h2>" + tr("MX Select Sound") + "</h2></b></p><p align=\"center\">" + tr("Version: ")
            + VERSION + "</p><p align=\"center\"><h3>" + tr("Program for selecting the default sound card in MX Linux")
            + "</h3></p><p align=\"center\"><a href=\"http://mxlinux.org\">http://mxlinux.org</a><br /></p>"
              "<p align=\"center\">"
            + tr("Copyright (c) MX Linux") + "<br /><br /></p>",
        QStringLiteral("license.html"), tr("%1 License").arg(windowTitle()));
}

void MainWindow::pushHelp_clicked()
{
    displayDoc(QStringLiteral("mx-select-sound.html"), tr("%1 Help").arg(tr("MX Select Sound")), true);
}

void MainWindow::updateTestButton()
{
    ui->pushTest->setEnabled(!m_defaultDevice.isEmpty() && !m_testProc);
}

void MainWindow::finishTest()
{
    m_testProc->deleteLater();
    m_testProc = nullptr;
    updateTestButton();
}

namespace
{
void playChannel(QProcess *proc, const QString &sink, int channel)
{
    const bool left = channel % 2 == 0;
    proc->start(QStringLiteral("paplay"),
                {QStringLiteral("--device=") + sink,
                 left ? QStringLiteral("--channel-map=front-left") : QStringLiteral("--channel-map=front-right"),
                 left ? QStringLiteral("/usr/share/sounds/alsa/Front_Left.wav")
                      : QStringLiteral("/usr/share/sounds/alsa/Front_Right.wav")});
}
} // namespace

// Test default sound card
void MainWindow::pushTest_clicked()
{
    if (m_testProc || m_defaultDevice.isEmpty())
        return;

    // Keep the entire test on the displayed device even if Apply changes it mid-test.
    const QString sink = m_pipewire ? m_defaultDevice : QString();
    if (m_pipewire && QStandardPaths::findExecutable(QStringLiteral("paplay")).isEmpty()) {
        QMessageBox::critical(this, tr("MX Select Sound"),
                              tr("paplay not found. Please install the pulseaudio-utils package."));
        return;
    }
    if (!m_pipewire && QStandardPaths::findExecutable(QStringLiteral("speaker-test")).isEmpty()) {
        QMessageBox::critical(this, tr("MX Select Sound"),
                              tr("speaker-test not found. Please install the alsa-utils package."));
        return;
    }
    auto *proc = new QProcess(this);
    m_testProc = proc;
    updateTestButton();
    connect(proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;

        QMessageBox::critical(this, tr("MX Select Sound"), tr("Could not play test sound."));
        finishTest();
    });
    connect(proc, &QProcess::finished, this,
            [this, proc, sink, channel = 0](int exitCode, QProcess::ExitStatus status) mutable {
        if (status != QProcess::NormalExit || exitCode != 0) {
            const QString err = proc->readAllStandardError().trimmed();
            const QString msg = err.isEmpty() ? tr("Could not play test sound.")
                                              : tr("Could not play test sound:\n%1").arg(err);
            QMessageBox::critical(this, tr("MX Select Sound"), msg);
        } else if (!sink.isEmpty() && ++channel < 8) {
            // Four left/right passes, matching speaker-test -l 4.
            QTimer::singleShot(0, proc, [proc, sink, channel] { playChannel(proc, sink, channel); });
            return;
        }
        finishTest();
    });
    if (!sink.isEmpty()) {
        playChannel(proc, sink, 0);
        return;
    }
    proc->start(QStringLiteral("speaker-test"),
                {QStringLiteral("-c"), QStringLiteral("2"),
                 QStringLiteral("-t"), QStringLiteral("wav"),
                 QStringLiteral("-l"), QStringLiteral("4")});
}
