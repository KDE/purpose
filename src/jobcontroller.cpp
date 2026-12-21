/*
    SPDX-FileCopyrightText: 2020 Nicolas Fella <nicolas.fella@gmx.de>
    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#include "jobcontroller.h"

#include "configuration.h"

namespace Purpose
{
void JobController::configure()
{
    // Purpose::Menu reuses the same dialog for subsequent actions. Keep the
    // running job's configuration in case it requests reconfiguration.
    if (m_state == Running) {
        return;
    }

    Q_ASSERT(m_model);
    Q_ASSERT(m_index >= 0);

    m_errorMessage.clear();
    m_configuration = m_model->configureJob(m_index);
    m_configuration->setUseSeparateProcess(false);
    Q_EMIT configChanged();

    if (m_configuration->isReady()) {
        startJob();
    } else {
        m_state = Configuring;
        Q_EMIT stateChanged();
    }
}

void JobController::startJob()
{
    if (m_state == Running) {
        return;
    }

    m_job = m_configuration->createJob();
    Q_ASSERT(m_job);

    connect(m_job, &QObject::destroyed, this, [this](QObject *job) {
        if (m_job == job) {
            m_job = nullptr;
            Q_EMIT jobChanged();
        }
    });

    connect(m_job, &KJob::result, this, [this](KJob *job) {
        if (m_state != Running || m_job != job) {
            return;
        }

        if (job->error() == Job::ReconfigureRequired && !m_configuration->configSourceCode().isEmpty()) {
            m_errorMessage = job->errorString();
            m_state = Configuring;
        } else if (job->error() == KJob::NoError) {
            m_state = Finished;
        } else {
            m_state = Error;
        }

        Q_EMIT stateChanged();
    });

    m_errorMessage.clear();
    m_state = Running;
    Q_EMIT jobChanged();
    Q_EMIT stateChanged();

    if (m_state == Running) {
        m_job->start();
    }
}

void JobController::cancel()
{
    if (m_state != Configuring && m_state != Running) {
        return;
    }

    m_state = Cancelled;
    m_errorMessage.clear();
    Q_EMIT stateChanged();
}

AlternativesModel *JobController::model() const
{
    return m_model;
}

void JobController::setModel(AlternativesModel *model)
{
    if (m_model != model) {
        m_model = model;
        Q_EMIT modelChanged();
        Q_EMIT runningLabelChanged();
    }
}

int JobController::index() const
{
    return m_index;
}

void JobController::setIndex(int index)
{
    if (index != m_index) {
        m_index = index;
        Q_EMIT indexChanged();
        Q_EMIT runningLabelChanged();
    }
}

JobController::State JobController::state() const
{
    return m_state;
}

Configuration *JobController::config() const
{
    return m_configuration;
}

Job *JobController::job() const
{
    return m_job;
}

QString JobController::runningLabel() const
{
    if (!m_model || m_index < 0) {
        return {};
    }
    return m_model->data(m_model->index(m_index, 0), AlternativesModel::RunningDisplayRole).toString();
}

QString JobController::errorMessage() const
{
    return m_errorMessage;
}

qint64 JobController::elapsedTime() const
{
    return m_job ? m_job->elapsedTime() : 0;
}
}

#include "moc_jobcontroller.cpp"
