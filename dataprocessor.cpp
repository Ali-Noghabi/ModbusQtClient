#include "dataprocessor.h"
#include <QDebug>
#include <algorithm>

DataProcessor::DataProcessor(QObject *parent)
    : QObject(parent)
    , m_chartUpdateTimer(new QTimer(this))
    , m_bufferSize(1000)
    , m_maxDataPoints(100)
{
    // Setup chart update timer (update every 1 second)
    m_chartUpdateTimer->setInterval(1000);
    connect(m_chartUpdateTimer, &QTimer::timeout, this, &DataProcessor::processChartData);
    m_chartUpdateTimer->start();
    
    qDebug() << "DataProcessor created";
}

DataProcessor::~DataProcessor()
{
    m_chartUpdateTimer->stop();
}

void DataProcessor::setBufferSize(int size)
{
    m_bufferSize = size;
}

void DataProcessor::setMaxDataPoints(int maxPoints)
{
    m_maxDataPoints = maxPoints;
}

QMap<QString, QList<DataPoint>> DataProcessor::getAllData() const
{
    return m_dataBuffer;
}

QList<DataPoint> DataProcessor::getDataForKey(const QString &key) const
{
    return m_dataBuffer.value(key, QList<DataPoint>());
}

QVariant DataProcessor::getLatestValue(const QString &key) const
{
    if (m_dataBuffer.contains(key) && !m_dataBuffer[key].isEmpty()) {
        return m_dataBuffer[key].last().value;
    }
    return QVariant();
}

QDateTime DataProcessor::getLatestTimestamp(const QString &key) const
{
    if (m_dataBuffer.contains(key) && !m_dataBuffer[key].isEmpty()) {
        return m_dataBuffer[key].last().timestamp;
    }
    return QDateTime();
}

void DataProcessor::onDataReceived(const QString &pkey, const QVariant &value)
{
    QDateTime now = QDateTime::currentDateTime();
    DataPoint dataPoint(now, value);
    
    // Add to buffer
    if (!m_dataBuffer.contains(pkey)) {
        m_dataBuffer[pkey] = QList<DataPoint>();
    }
    
    m_dataBuffer[pkey].append(dataPoint);
    
    // Trim buffer if necessary
    trimDataBuffer(pkey);
    
    qDebug() << "Data received for" << pkey << ":" << value << "at" << now.toString();
    
    // Emit immediate update
    emit dataUpdated(pkey, value);
}

void DataProcessor::clearData()
{
    m_dataBuffer.clear();
    qDebug() << "Data buffer cleared";
}

void DataProcessor::processChartData()
{
    // Emit chart data for all keys
    for (auto it = m_dataBuffer.begin(); it != m_dataBuffer.end(); ++it) {
        emitChartData(it.key());
    }
}

void DataProcessor::trimDataBuffer(const QString &key)
{
    if (!m_dataBuffer.contains(key)) {
        return;
    }
    
    QList<DataPoint> &dataPoints = m_dataBuffer[key];
    
    // Remove old data points if we have too many
    while (dataPoints.size() > m_maxDataPoints) {
        dataPoints.removeFirst();
    }
    
    // Also ensure we don't exceed total buffer size
    while (dataPoints.size() > m_bufferSize) {
        dataPoints.removeFirst();
    }
}

void DataProcessor::emitChartData(const QString &key)
{
    if (!m_dataBuffer.contains(key) || m_dataBuffer[key].isEmpty()) {
        return;
    }
    
    const QList<DataPoint> &dataPoints = m_dataBuffer[key];
    
    QList<QDateTime> timestamps;
    QList<QVariant> values;
    
    // Get last N data points for charting
    int startIndex = qMax(0, dataPoints.size() - m_maxDataPoints);
    for (int i = startIndex; i < dataPoints.size(); ++i) {
        timestamps.append(dataPoints[i].timestamp);
        values.append(dataPoints[i].value);
    }
    
    emit chartDataReady(key, timestamps, values);
}