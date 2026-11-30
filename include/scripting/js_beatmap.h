#pragma once

#include "project/beatmap_data.h"

#include <QJSValue>
#include <QObject>

class QJSEngine;

/**
 * The beatmap for scripts. data() is the plain values (title, timingPoints,
 * hitObjects, ...); the bootstrap in script_host.cpp adds the helpers below
 * to it, freezes it and makes it the global `Beatmap`.
 *
 * The helpers use the same beat grid as the timeline, so a script's snapped
 * times land on its ticks. Times they return are whole ms, as storyboards
 * use them. A wrong argument is a TypeError naming the call.
 */
class js_beatmap : public QObject {
    Q_OBJECT

    public:
        js_beatmap(QJSEngine* eng, const beatmap_data& data, QObject* parent = nullptr);

        // A new JS object with the beatmap's values.
        QJSValue data() const;

        Q_INVOKABLE QJSValue bpmAt(const QJSValue& time);
        Q_INVOKABLE QJSValue beatLengthAt(const QJSValue& time);
        Q_INVOKABLE QJSValue snap(const QJSValue& time, const QJSValue& divisor);
        Q_INVOKABLE QJSValue beats(const QJSValue& start, const QJSValue& end, const QJSValue& divisor);

    private:
        QJSEngine* m_eng;
        beatmap_data m_data;
        beat_grid m_grid;

        // The divisor, or 0 after throwing.
        int read_divisor(const QJSValue& value, const QString& where);
        QJSValue fail(const QString& message);
};
