#ifndef DATAPROCESSOR_H
#define DATAPROCESSOR_H

#include <QObject>
#include <QMap>
#include <QVariant>
#include <QDateTime>
#include <QTimer>

struct DataPoint {
    QDateTime timestamp;
    QVariant value;
    
    DataPoint() = default;
    DataPoint(const QDateTime &ts, const QVariant &val) : timestamp(ts), value(val) {}
};

class DataProcessor : public QObject
{
    Q_OBJECT

public:
    explicit DataProcessor(QObject *parent = nullptr);
    ~DataProcessor();

    void setBufferSize(int size);
    void setMaxDataPoints(int maxPoints);
    QMap<QString, QList<DataPoint>> getAllData() const;
    QList<DataPoint> getDataForKey(const QString &key) const;
    QVariant getLatestValue(const QString &key) const;
    QDateTime getLatestTimestamp(const QString &key) const;

public slots:
    void onDataReceived(const QString &pkey, const QVariant &value);
    void clearData();

signals:
    void dataUpdated(const QString &pkey, const QVariant &value);
    void chartDataReady(const QString &pkey, const QList<QDateTime> &timestamps, const QList<QVariant> &values);

private slots:
    void processChartData();

private:
    QMap<QString, QList<DataPoint>> m_dataBuffer;
    QTimer *m_chartUpdateTimer;
    int m_bufferSize;
    int m_maxDataPoints;
    
    void trimDataBuffer(const QString &key);
    void emitChartData(const QString &key);
};

#endif // DATAPROCESSOR_H