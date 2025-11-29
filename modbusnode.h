#ifndef MODBUSNODE_H
#define MODBUSNODE_H

#include <QObject>
#include <QTimer>
#include <QQueue>
#include <QMap>
#include <QVariant>
#include <QModbusDataUnit>
#include <QModbusReply>
#include <QThread>
#include <QMutex>
#include <QWaitCondition>
#include <QDateTime>

#include "modbusregisterconfig.h"
#include "modbusconnection.h"

struct RegisterBatch
{
    int                          device;
    QString                      addressType;
    int                          startAddress;
    int                          count;
    QList<ModbusRegisterConfig>  configs;
    QDateTime                    lastProcessedTime;

    bool  operator<(const RegisterBatch &other) const
    {
        if (device != other.device) { return device < other.device; }

        if (addressType != other.addressType) { return addressType < other.addressType; }

        return startAddress < other.startAddress;
    }
};

struct BatchInfo
{
    RegisterBatch batch;
    int intervalMs;
    QDateTime lastRequestTime;
    bool isPending;
    QDateTime lastProcessedTime;
    
    BatchInfo() : intervalMs(0), isPending(false) {}
};

struct QueuedRequest
{
    RegisterBatch  batch;
    QDateTime      scheduledTime;
    int            retryCount;

    bool  operator<(const QueuedRequest &other) const
    {
        return scheduledTime < other.scheduledTime;
    }
};

class ModbusNode: public QObject
{
    Q_OBJECT

public:
    explicit ModbusNode(ModbusConnection *connection, QObject *parent = nullptr);

    ~ModbusNode();

    void                           setRegisterConfigs(const QList<ModbusRegisterConfig> &configs);

    void                           startPolling();

    void                           stopPolling();

    bool                           isPolling() const;

signals:
    void                           dataReceived(const QString &pkey, const QVariant &value);

    void                           errorOccurred(const QString &error);

private slots:
    void                           processQueue();

    void                           onModbusReplyReady();

    void                           onConnectionStateChanged(bool connected);

private:
    // Configuration and batching
    void                           createBatches();

    QList<RegisterBatch>           batchRegisters(const QList<ModbusRegisterConfig> &configs);

    int                            calculateBatchInterval(const RegisterBatch &batch);

    QModbusDataUnit::RegisterType  getAddressType(const QString &addressType);

    // Data processing
        QVariant                       parseRegisterData(const QModbusDataUnit &dataUnit, const ModbusRegisterConfig &config);

    QVariant                       parseMultiRegisterValue(const QVector<quint16> &registers, const QString &format,
                                                           const QString &order, int divider);

    QVariant                       parseStringValue(const QVector<quint16> &registers);

    QVariant                       parseByteArrayValue(const QVector<quint16> &registers);

    // Endianness handling functions
    QByteArray                     createByteArray2Bytes(const QVector<quint16> &values, const QString &order);
    QByteArray                     createByteArray4Bytes(const QVector<quint16> &values, const QString &order);
    QByteArray                     createByteArray8Bytes(const QVector<quint16> &values, const QString &order);

    // Data type conversion functions
    bool                           convertToBoolean(const QVector<quint16> &values);
    QByteArray                     convertToBinary(const QVector<quint16> &values, int bits);
    QString                        convertToHex(const QVector<quint16> &values, int bits);
    qint8                          convertToInt8(const QVector<quint16> &values, const QString &order);
    quint8                         convertToUInt8(const QVector<quint16> &values, const QString &order);
    qint16                         convertToInt16(const QVector<quint16> &values, const QString &order);
    quint16                        convertToUInt16(const QVector<quint16> &values, const QString &order);
    qint32                         convertToInt32(const QVector<quint16> &values, const QString &order);
    quint32                        convertToUInt32(const QVector<quint16> &values, const QString &order);
    qint64                         convertToInt64(const QVector<quint16> &values, const QString &order);
    quint64                        convertToUInt64(const QVector<quint16> &values, const QString &order);
    float                          convertToFloat(const QVector<quint16> &values, const QString &order);
    double                         convertToDouble(const QVector<quint16> &values, const QString &order);

    // Queue management
    bool                           executeReadRequest(const RegisterBatch &batch);
    void                           enqueueRequest(const RegisterBatch &batch);

    // Utility methods
    QString                        getErrorString(QModbusDevice::Error error) const;

private:
    ModbusConnection                    *m_connection;
    QList<ModbusRegisterConfig>          m_configs;
    QList<BatchInfo>                   m_batchInfos;        // New: batch info with intervals
    QQueue<RegisterBatch>               m_requestQueue;      // New: simple batch queue
    QMap<QModbusReply*, RegisterBatch>   m_pendingReplies;    // Simplified: map reply to batch
    QTimer                             *m_queueTimer;
    bool                                m_isPolling;         // Keep existing flag
    bool                                m_isProcessingRequest; // New: flag for single request at a time

    // Constants
    static const int  MAX_REGISTERS_3X_4X = 125;
    static const int  MAX_BITS_0X_1X      = 2000;
    static const int  MAX_RETRIES         = 3;
    static const int  RETRY_BACKOFF_MS    = 1000;
};

#endif // MODBUSNODE_H
