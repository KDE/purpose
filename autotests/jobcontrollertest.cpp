/*
    SPDX-FileCopyrightText: 2026 Ramil Nurmanov <ramil2004nur@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../src/jobcontroller.h"

#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

#include <purpose/configuration.h>

using namespace Qt::StringLiterals;
using Purpose::Job;
using Purpose::JobController;

class JobControllerTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void result_data();
    void result();
    void cancelRunning();
};

static int testPluginIndex(Purpose::AlternativesModel &model)
{
    for (int row = 0; row < model.rowCount(); ++row) {
        if (model.index(row).data(Purpose::AlternativesModel::PluginIdRole).toString() == u"jobcontrollertestplugin"_s) {
            return row;
        }
    }
    return -1;
}

void JobControllerTest::result_data()
{
    QTest::addColumn<bool>("hasConfiguration");
    QTest::addColumn<bool>("async");
    QTest::addColumn<int>("error");
    QTest::addColumn<JobController::State>("expectedState");
    QTest::addColumn<bool>("cancel");

    QTest::newRow("synchronous-reconfigure") << true << false << int(Job::ReconfigureRequired) << JobController::Configuring << false;
    QTest::newRow("asynchronous-reconfigure") << true << true << int(Job::ReconfigureRequired) << JobController::Configuring << false;
    QTest::newRow("cancel-after-reconfigure") << true << false << int(Job::ReconfigureRequired) << JobController::Configuring << true;
    QTest::newRow("ordinary-error") << true << false << int(KJob::UserDefinedError + 1) << JobController::Error << false;
    QTest::newRow("no-configuration") << false << true << int(Job::ReconfigureRequired) << JobController::Error << false;
    QTest::newRow("synchronous-success") << false << false << int(KJob::NoError) << JobController::Finished << false;
}

void JobControllerTest::result()
{
    QFETCH(bool, hasConfiguration);
    QFETCH(bool, async);
    QFETCH(int, error);
    QFETCH(JobController::State, expectedState);
    QFETCH(bool, cancel);

    const QDir dataDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    QFile configFile(dataDir.filePath(u"kf6/purpose/jobcontrollertestplugin_config.qml"_s));
    bool removeConfig = false;
    const auto cleanup = qScopeGuard([&] {
        if (removeConfig) {
            configFile.remove();
        }
    });
    if (hasConfiguration) {
        QVERIFY(dataDir.mkpath(u"kf6/purpose"_s));
        QVERIFY2(configFile.open(QIODevice::WriteOnly | QIODevice::NewOnly), qPrintable(configFile.errorString()));
        removeConfig = true;
        const QByteArray configuration = "import QtQuick\nItem { property var urls; property string mimeType; property string value }\n";
        QCOMPARE(configFile.write(configuration), configuration.size());
        configFile.close();
    }

    QJsonObject data{{u"urls"_s, QJsonArray{u"file:///test"_s}}, {u"mimeType"_s, u"text/plain"_s}, {u"async"_s, async}, {u"error"_s, error}};
    if (!hasConfiguration) {
        data.insert(u"value"_s, error == KJob::NoError ? u"corrected"_s : u"original"_s);
    }
    Purpose::AlternativesModel model;
    model.setPluginType(u"Export"_s);
    model.setInputData(data);
    const int row = testPluginIndex(model);
    QVERIFY(row >= 0);

    JobController controller;
    controller.setModel(&model);
    controller.setIndex(row);

    QList<JobController::State> states;
    int resultError = -1;
    QJsonObject resultOutput;
    connect(&controller, &JobController::stateChanged, this, [&] {
        states.append(controller.state());
        if (controller.state() == JobController::Finished || controller.state() == JobController::Error) {
            resultError = controller.job()->error();
            resultOutput = controller.job()->output();
        }
    });

    controller.configure();
    auto *configuration = controller.config();
    QCOMPARE(!configuration->configSourceCode().isEmpty(), hasConfiguration);
    if (hasConfiguration) {
        QCOMPARE(controller.state(), JobController::Configuring);
        QVERIFY(controller.errorMessage().isEmpty());
        states.clear();
        data.insert(u"value"_s, u"original"_s);
        configuration->setData(data);
        controller.startJob();
    }

    if (async) {
        QCOMPARE(controller.state(), JobController::Running);
        QTRY_COMPARE(controller.state(), expectedState);
    } else {
        QCOMPARE(controller.state(), expectedState);
    }
    QCOMPARE(states, (QList{JobController::Running, expectedState}));

    if (expectedState != JobController::Configuring) {
        QCOMPARE(resultError, error);
        QVERIFY(controller.errorMessage().isEmpty());
        return;
    }

    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!controller.job());
    QCOMPARE(controller.errorMessage(), u"Invalid value"_s);
    QCOMPARE(controller.config(), configuration);
    QCOMPARE(configuration->data(), data);

    if (cancel) {
        controller.cancel();
        QCOMPARE(controller.state(), JobController::Cancelled);
        QVERIFY(controller.errorMessage().isEmpty());
        QCOMPARE(resultError, -1);
        return;
    }

    data.insert(u"value"_s, u"corrected"_s);
    configuration->setData(data);
    states.clear();
    controller.startJob();
    QVERIFY(controller.errorMessage().isEmpty());
    QTRY_COMPARE(controller.state(), JobController::Finished);
    QCOMPARE(states, (QList{JobController::Running, JobController::Finished}));
    QCOMPARE(resultError, int(KJob::NoError));
    QCOMPARE(resultOutput.value(u"url"_s).toString(), u"corrected"_s);
}

void JobControllerTest::cancelRunning()
{
    Purpose::AlternativesModel model;
    model.setPluginType(u"Export"_s);
    model.setInputData({{u"urls"_s, QJsonArray{u"file:///test"_s}},
                        {u"mimeType"_s, u"text/plain"_s},
                        {u"value"_s, u"corrected"_s},
                        {u"async"_s, true}});
    const int row = testPluginIndex(model);
    QVERIFY(row >= 0);

    JobController controller;
    controller.setModel(&model);
    controller.setIndex(row);
    controller.configure();
    QCOMPARE(controller.state(), JobController::Running);
    QVERIFY(controller.job());

    QSignalSpy stateSpy(&controller, &JobController::stateChanged);
    QSignalSpy resultSpy(controller.job(), &KJob::result);
    controller.cancel();
    QTRY_COMPARE(resultSpy.count(), 1);
    QCOMPARE(stateSpy.count(), 1);
    QCOMPARE(controller.state(), JobController::Cancelled);
}

QTEST_GUILESS_MAIN(JobControllerTest)

#include "jobcontrollertest.moc"
