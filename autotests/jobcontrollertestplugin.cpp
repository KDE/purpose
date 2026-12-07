/*
    SPDX-FileCopyrightText: 2026 Ramil Nurmanov <ramil2004nur@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include <purpose/pluginbase.h>

#include <KPluginFactory>
#include <QTimer>

using namespace Qt::StringLiterals;

class TestJob : public Purpose::Job
{
public:
    void start() override
    {
        if (data().value(u"async"_s).toBool()) {
            QTimer::singleShot(0, this, &TestJob::complete);
        } else {
            complete();
        }
    }

private:
    void complete()
    {
        const auto value = data().value(u"value"_s);
        if (value.toString() == u"corrected"_s) {
            setOutput({{u"url"_s, value}});
        } else {
            setError(data().value(u"error"_s).toInt());
            setErrorText(u"Invalid value"_s);
        }
        emitResult();
    }
};

class TestPlugin : public Purpose::PluginBase
{
    Q_OBJECT

public:
    using PluginBase::PluginBase;

    Purpose::Job *createJob() const override
    {
        return new TestJob;
    }
};

K_PLUGIN_CLASS_WITH_JSON(TestPlugin, "jobcontrollertestplugin.json")

#include "jobcontrollertestplugin.moc"
