#ifndef AUDIOCOVERARTRUNNABLE_H
#define AUDIOCOVERARTRUNNABLE_H

#include <QRunnable>
#include <QString>
#include <QObject>
#include <QPointer>

class AudioCoverArtRunnable : public QRunnable {
public:
    AudioCoverArtRunnable(const QString& filePath, const QString& cachePath, QObject* model);
    void run() override;

private:
    QString m_filePath;
    QString m_cachePath;
    QPointer<QObject> m_model;
};

#endif // AUDIOCOVERARTRUNNABLE_H
