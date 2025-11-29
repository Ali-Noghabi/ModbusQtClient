#include "modbusnode.h"
#include <QDebug>
#include <QDateTime>
#include <QtEndian>
#include <QBitArray>

ModbusNode::ModbusNode(ModbusConnection *connection, QObject *parent)
    : QObject(parent)
    , m_connection(connection)
    , m_queueTimer(new QTimer(this))
    , m_isPolling(false)
    , m_isProcessingRequest(false)
{
    // Setup queue processing timer
    m_queueTimer->setSingleShot(false);
    m_queueTimer->setInterval(100); // Process queue every 100ms
    connect(m_queueTimer, &QTimer::timeout, this, &ModbusNode::processQueue);
    
    // Connect to connection state changes
    if (m_connection) {
        connect(m_connection, &ModbusConnection::connectionStateChanged,
                this, &ModbusNode::onConnectionStateChanged);
    }
    
    qDebug() << "ModbusNode created";
}

ModbusNode::~ModbusNode()
{
    stopPolling();
}

void ModbusNode::setRegisterConfigs(const QList<ModbusRegisterConfig> &configs)
{
    m_configs = configs;
    m_requestQueue.clear();
    m_pendingReplies.clear();
    m_isProcessingRequest = false;
    createBatches();
    
    qDebug() << "Register configs set, created" << m_batchInfos.size() << "batch infos";
}

void ModbusNode::startPolling()
{
    if (m_isPolling) {
        return;
    }
    
    if (!m_connection || !m_connection->isConnected()) {
        emit errorOccurred("Not connected to Modbus server");
        return;
    }
    
    m_isPolling = true;
    m_isProcessingRequest = false;
    m_requestQueue.clear();
    
    qDebug() << "Starting polling for" << m_batchInfos.size() << "batch infos";
    
    // Timer will handle interval-based scheduling
    m_queueTimer->start();
}

void ModbusNode::stopPolling()
{
    m_isPolling = false;
    m_isProcessingRequest = false;
    m_queueTimer->stop();
    
    // Cancel all pending replies
    for (auto it = m_pendingReplies.begin(); it != m_pendingReplies.end(); ++it) {
        if (it.key()) {
            it.key()->deleteLater();
        }
    }
    m_pendingReplies.clear();
    m_requestQueue.clear();
    
    qDebug() << "Polling stopped";
}

bool ModbusNode::isPolling() const
{
    return m_isPolling;
}

void ModbusNode::createBatches()
{
    m_batchInfos.clear();
    
    // Group configs by device and address type
    QMap<int, QMap<QString, QList<ModbusRegisterConfig>>> groupedConfigs;
    for (const ModbusRegisterConfig &config : m_configs) {
        if (config.isEmpty()) {
            continue;
        }
        groupedConfigs[config.device][config.addressType].append(config);
    }
    
    // Create batches for each group
    for (auto deviceIt = groupedConfigs.begin(); deviceIt != groupedConfigs.end(); ++deviceIt) {
        int device = deviceIt.key();
        for (auto typeIt = deviceIt.value().begin(); typeIt != deviceIt.value().end(); ++typeIt) {
            QString addressType = typeIt.key();
            QList<ModbusRegisterConfig> configs = typeIt.value();
            
            // Sort configs by address
            std::sort(configs.begin(), configs.end(), [](const ModbusRegisterConfig &a, const ModbusRegisterConfig &b) {
                return a.address < b.address;
            });
            
            // Create batches using existing logic
            QList<RegisterBatch> batches = batchRegisters(configs);
            
            // Create BatchInfo for each batch
            for (const RegisterBatch &batch : batches) {
                BatchInfo batchInfo;
                batchInfo.batch = batch;
                batchInfo.intervalMs = calculateBatchInterval(batch);
                batchInfo.lastRequestTime = QDateTime::currentDateTime().addMSecs(-batchInfo.intervalMs); // Start immediately
                batchInfo.isPending = false;
                batchInfo.lastProcessedTime = QDateTime::currentDateTime();
                
                m_batchInfos.append(batchInfo);
                
                qDebug() << "Created batch: device" << batch.device 
                         << "type" << batch.addressType 
                         << "start" << batch.startAddress 
                         << "count" << batch.count
                         << "interval" << batchInfo.intervalMs << "ms"
                         << "configs" << batch.configs.size();
            }
        }
    }
    
    qDebug() << "Total batch infos created:" << m_batchInfos.size();
}

QList<RegisterBatch> ModbusNode::batchRegisters(const QList<ModbusRegisterConfig> &configs)
{
    QList<RegisterBatch> batches;
    
    if (configs.isEmpty()) {
        return batches;
    }
    
    RegisterBatch currentBatch;
    currentBatch.device = configs.first().device;
    currentBatch.addressType = configs.first().addressType;
    currentBatch.startAddress = configs.first().address;
    currentBatch.count = 0;
    
    for (const ModbusRegisterConfig &config : configs) {
        bool isNewBatch = false;
        
        // Check if we need a new batch
        if (currentBatch.configs.isEmpty()) {
            // First config in batch
            currentBatch.startAddress = config.address;
            currentBatch.count = config.count;
        } else {
            // Check if we can add this register to current batch
            // Calculate the range if we include this register
            int newStart = qMin(currentBatch.startAddress, config.address);
            int newEnd = qMax(currentBatch.startAddress + currentBatch.count - 1, config.address + config.count - 1);
            int newCount = newEnd - newStart + 1;
            
            // Check batch size limits
            bool isBitType = (config.addressType.toUpper() == "0X" || config.addressType.toUpper() == "1X");
            int maxCount = isBitType ? MAX_BITS_0X_1X : MAX_REGISTERS_3X_4X;
            
            if (newCount > maxCount) {
                isNewBatch = true;
            } else {
                // Extend the batch to include this register
                currentBatch.startAddress = newStart;
                currentBatch.count = newCount;
            }
        }
        
        if (isNewBatch) {
            batches.append(currentBatch);
            currentBatch = RegisterBatch();
            currentBatch.device = config.device;
            currentBatch.addressType = config.addressType;
            currentBatch.startAddress = config.address;
            currentBatch.count = config.count;
        }
        
        currentBatch.configs.append(config);
    }
    
    // Add the last batch
    if (!currentBatch.configs.isEmpty()) {
        batches.append(currentBatch);
    }
    
    return batches;
}

int ModbusNode::calculateBatchInterval(const RegisterBatch &batch)
{
    // Find the minimum period among configs in this batch
    int minPeriod = INT_MAX;
    for (const ModbusRegisterConfig &config : batch.configs) {
        if (config.period < minPeriod) {
            minPeriod = config.period;
        }
    }
    return minPeriod;
}

QModbusDataUnit::RegisterType ModbusNode::getAddressType(const QString &addressType)
{
    QString upperType = addressType.toUpper();
    if (upperType == "0X") {
        return QModbusDataUnit::Coils;
    } else if (upperType == "1X") {
        return QModbusDataUnit::DiscreteInputs;
    } else if (upperType == "3X") {
        return QModbusDataUnit::InputRegisters;
    } else if (upperType == "4X") {
        return QModbusDataUnit::HoldingRegisters;
    }
    
    // Default to holding registers
    return QModbusDataUnit::HoldingRegisters;
}

void ModbusNode::processQueue()
{
    if (!m_isPolling || !m_connection || !m_connection->isConnected()) {
        return;
    }
    
    // Send next request if not currently processing
    if (!m_isProcessingRequest && !m_requestQueue.isEmpty()) {
        RegisterBatch nextBatch = m_requestQueue.dequeue();
        if (executeReadRequest(nextBatch)) {
            m_isProcessingRequest = true;
            
            // Mark batch as pending and update last processed time
            for (BatchInfo &batchInfo : m_batchInfos) {
                if (batchInfo.batch.device == nextBatch.device &&
                    batchInfo.batch.addressType == nextBatch.addressType &&
                    batchInfo.batch.startAddress == nextBatch.startAddress) {
                    
                    batchInfo.isPending = true;
                    batchInfo.lastProcessedTime = QDateTime::currentDateTime();
                    break;
                }
            }
            
            qDebug() << "Sent request for batch: device" << nextBatch.device 
                     << "type" << nextBatch.addressType 
                     << "address" << nextBatch.startAddress 
                     << "count" << nextBatch.count;
        }
    }
    
    // Check all batches for interval-based scheduling
    QDateTime now = QDateTime::currentDateTime();
    for (BatchInfo &batchInfo : m_batchInfos) {
        if (!batchInfo.isPending && 
            batchInfo.lastRequestTime.msecsTo(now) >= batchInfo.intervalMs) {
            
            // Check if this batch is already in queue
            bool alreadyInQueue = false;
            for (const RegisterBatch &queued : m_requestQueue) {
                if (queued.device == batchInfo.batch.device && 
                    queued.addressType == batchInfo.batch.addressType &&
                    queued.startAddress == batchInfo.batch.startAddress) {
                    alreadyInQueue = true;
                    break;
                }
            }
            
            if (!alreadyInQueue) {
                m_requestQueue.enqueue(batchInfo.batch);
                batchInfo.isPending = true;
                
                qDebug() << "Enqueued batch for interval: device" << batchInfo.batch.device 
                         << "type" << batchInfo.batch.addressType 
                         << "address" << batchInfo.batch.startAddress 
                         << "after" << batchInfo.intervalMs << "ms";
            }
        }
    }
}

bool ModbusNode::executeReadRequest(const RegisterBatch &batch)
{
    if (!m_connection || !m_connection->isConnected()) {
        return false;
    }
    
    QModbusDataUnit::RegisterType registerType = getAddressType(batch.addressType);
    
    // Convert Modbus address to 0-based address for Qt
    // Modbus addresses are typically 1-based (40001, 30001, etc.)
    // but Qt expects 0-based addresses
    int startAddress = batch.startAddress;
    if (startAddress >= 40000) {
        startAddress = startAddress - 40001; // Holding registers
    } else if (startAddress >= 30000) {
        startAddress = startAddress - 30001; // Input registers  
    } else if (startAddress >= 10000) {
        startAddress = startAddress - 10001; // Discrete inputs
    } else if (startAddress >= 1) {
        startAddress = startAddress - 1; // Coils
    }
    
    qDebug() << "Sending request: device" << batch.device 
             << "type" << batch.addressType 
             << "orig address" << batch.startAddress 
             << "qt address" << startAddress
             << "count" << batch.count
             << "function code" << registerType;
    
    QModbusDataUnit dataUnit(registerType, startAddress, batch.count);
    
    QModbusReply *reply = m_connection->getModbusClient()->sendReadRequest(dataUnit, batch.device);
    
    if (!reply) {
        emit errorOccurred(QString("Failed to send read request for device %1").arg(batch.device));
        return false;
    }
    
    // Connect reply finished signal
    connect(reply, &QModbusReply::finished, this, &ModbusNode::onModbusReplyReady);
    
    // Store pending reply mapped to batch
    m_pendingReplies[reply] = batch;
    
    return true;
}

void ModbusNode::enqueueRequest(const RegisterBatch &batch)
{
    m_requestQueue.enqueue(batch);
}

void ModbusNode::onModbusReplyReady()
{
    QModbusReply *reply = qobject_cast<QModbusReply*>(sender());
    if (!reply) {
        return;
    }
    
    if (!m_pendingReplies.contains(reply)) {
        reply->deleteLater();
        return;
    }
    
    RegisterBatch batch = m_pendingReplies.take(reply);
    m_isProcessingRequest = false; // Clear processing flag
    
    if (reply->error() == QModbusDevice::NoError) {
        // Success - process the data
        QModbusDataUnit dataUnit = reply->result();
        
        qDebug() << "Read successful: device" << batch.device 
                 << "type" << batch.addressType 
                 << "address" << batch.startAddress 
                 << "count" << dataUnit.valueCount();
        
        // Process each register in the batch
        for (const ModbusRegisterConfig &config : batch.configs) {
            // Calculate offset based on original addresses
            int offset = config.address - batch.startAddress;
            
            if (offset >= 0 && offset + config.count <= dataUnit.valueCount()) {
                // Extract the relevant portion of the data unit
                QModbusDataUnit configDataUnit(dataUnit.registerType(), 
                                              config.address, 
                                              config.count);
                
                for (int i = 0; i < config.count; ++i) {
                    configDataUnit.setValue(i, dataUnit.value(offset + i));
                }
                
                QVariant value = parseRegisterData(configDataUnit, config);
                emit dataReceived(config.pkey, value);
            }
        }
        
        // Update batch info
        for (BatchInfo &batchInfo : m_batchInfos) {
            if (batchInfo.batch.device == batch.device &&
                batchInfo.batch.addressType == batch.addressType &&
                batchInfo.batch.startAddress == batch.startAddress) {
                
                batchInfo.lastRequestTime = QDateTime::currentDateTime();
                batchInfo.isPending = false;
                break;
            }
        }
    } else {
        // Error occurred
        QString errorString = getErrorString(reply->error());
        qDebug() << "Read error for device" << batch.device << ":" << errorString;
        emit errorOccurred(QString("Read error for device %1: %2").arg(batch.device).arg(errorString));
        
        // Mark batch as not pending so it can be retried
        for (BatchInfo &batchInfo : m_batchInfos) {
            if (batchInfo.batch.device == batch.device &&
                batchInfo.batch.addressType == batch.addressType &&
                batchInfo.batch.startAddress == batch.startAddress) {
                
                batchInfo.isPending = false;
                break;
            }
        }
    }
    
    reply->deleteLater();
}

QVariant ModbusNode::parseRegisterData(const QModbusDataUnit &dataUnit, const ModbusRegisterConfig &config)
{
    QVector<quint16> registers;
    for (int i = 0; i < dataUnit.valueCount(); ++i) {
        registers.append(dataUnit.value(i));
    }
    
    if (config.format == "string") {
        return parseStringValue(registers);
    } else if (config.format == "byte-array") {
        return parseByteArrayValue(registers);
    } else {
        return parseMultiRegisterValue(registers, config.format, config.registerOrder, config.divider);
    }
}

QVariant ModbusNode::parseMultiRegisterValue(const QVector<quint16> &registers, const QString &format, 
                                           const QString &order, int divider)
{
    if (registers.isEmpty()) {
        return QVariant();
    }
    
    QVariant result;
    
    // Parse based on format using the new conversion functions
    if (format == "boolean") {
        result = convertToBoolean(registers);
    } else if (format == "binary") {
        result = convertToBinary(registers, registers.size() * 16);
    } else if (format == "hex8") {
        result = convertToHex(registers, 8);
    } else if (format == "hex16") {
        result = convertToHex(registers, 16);
    } else if (format == "hex32") {
        result = convertToHex(registers, 32);
    } else if (format == "hex64") {
        result = convertToHex(registers, 64);
    } else if (format == "dec8") {
        result = convertToInt8(registers, order);
    } else if (format == "u-dec8") {
        result = convertToUInt8(registers, order);
    } else if (format == "dec16") {
        result = convertToInt16(registers, order);
    } else if (format == "u-dec16") {
        result = convertToUInt16(registers, order);
    } else if (format == "dec32") {
        result = convertToInt32(registers, order);
    } else if (format == "u-dec32") {
        result = convertToUInt32(registers, order);
    } else if (format == "dec64") {
        result = convertToInt64(registers, order);
    } else if (format == "u-dec64") {
        result = convertToUInt64(registers, order);
    } else if (format == "float") {
        result = convertToFloat(registers, order);
    } else if (format == "double") {
        result = convertToDouble(registers, order);
    } else {
        qDebug() << "Unsupported format:" << format;
        return QVariant();
    }
    
    // Apply divider for numeric types
    if (divider != 0 && (format.startsWith("dec") || format.startsWith("u-dec") || 
                         format == "float" || format == "double")) {
        if (result.type() == QMetaType::Int || result.type() == QMetaType::LongLong ||
            result.type() == QMetaType::UInt || result.type() == QMetaType::ULongLong) {
            qlonglong value = result.toLongLong();
            result = value / divider;
        } else if (result.type() == QMetaType::Double || result.type() == QMetaType::Float) {
            double value = result.toDouble();
            result = value / divider;
        }
    }
    
    return result;
}

QVariant ModbusNode::parseStringValue(const QVector<quint16> &registers)
{
    QByteArray byteArray;
    for (quint16 reg : registers) {
        byteArray.append(static_cast<char>((reg >> 8) & 0xFF));
        byteArray.append(static_cast<char>(reg & 0xFF));
    }
    
    // Remove null terminators and trim whitespace
    QString result = QString::fromLatin1(byteArray).trimmed();
    result = result.replace('\0', "");
    
    return result;
}

QVariant ModbusNode::parseByteArrayValue(const QVector<quint16> &registers)
{
    QByteArray byteArray;
    for (quint16 reg : registers) {
        byteArray.append(static_cast<char>((reg >> 8) & 0xFF));
        byteArray.append(static_cast<char>(reg & 0xFF));
    }
    
    return byteArray;
}

void ModbusNode::onConnectionStateChanged(bool connected)
{
    qDebug() << "Connection state changed:" << (connected ? "Connected" : "Disconnected");

    if (!connected && m_isPolling) {
        qDebug() << "Connection lost, stopping polling";
        stopPolling();
    } else if (connected && !m_isPolling && !m_requestQueue.isEmpty()) {
        qDebug() << "Connection restored, restarting polling";
        startPolling();
    }
}

QString ModbusNode::getErrorString(QModbusDevice::Error error) const
{
    switch (error) {
    case QModbusDevice::NoError:
        return "No error";
    case QModbusDevice::ConnectionError:
        return "Connection error";
    case QModbusDevice::ProtocolError:
        return "Protocol error";
    case QModbusDevice::ReplyAbortedError:
        return "Reply aborted";
    case QModbusDevice::TimeoutError:
        return "Timeout";
    case QModbusDevice::UnknownError:
    default:
        return "Unknown error";
    }
}

// Endianness handling functions
QByteArray ModbusNode::createByteArray2Bytes(const QVector<quint16> &values, const QString &order)
{
    if (values.size() != 1) {
        qDebug() << "Invalid number of values for 2-byte conversion. Expected 1, got" << values.size();
        return QByteArray();
    }

    quint16 reg = values[0];
    quint8 high = (reg >> 8) & 0xFF;
    quint8 low = reg & 0xFF;

    QByteArray result(2, 0);
    
    if (order.toLower() == "big-endian") {
        // AB
        result[0] = high;
        result[1] = low;
    } else if (order.toLower() == "little-endian") {
        // BA
        result[0] = low;
        result[1] = high;
    } else {
        qDebug() << "Unknown byte order for 2 bytes:" << order << ". Using big-endian as default.";
        result[0] = high;
        result[1] = low;
    }
    
    return result;
}

QByteArray ModbusNode::createByteArray4Bytes(const QVector<quint16> &values, const QString &order)
{
    if (values.size() != 2) {
        qDebug() << "Invalid number of values for 4-byte conversion. Expected 2, got" << values.size();
        return QByteArray();
    }

    quint16 reg0 = values[0];
    quint16 reg1 = values[1];
    
    quint8 reg0_high = (reg0 >> 8) & 0xFF;
    quint8 reg0_low = reg0 & 0xFF;
    quint8 reg1_high = (reg1 >> 8) & 0xFF;
    quint8 reg1_low = reg1 & 0xFF;

    QByteArray result(4, 0);
    
    if (order.toLower() == "big-endian") {
        // ABCD
        result[0] = reg0_high;
        result[1] = reg0_low;
        result[2] = reg1_high;
        result[3] = reg1_low;
    } else if (order.toLower() == "little-endian") {
        // DCBA
        result[0] = reg1_low;
        result[1] = reg1_high;
        result[2] = reg0_low;
        result[3] = reg0_high;
    } else if (order.toLower() == "mid-big-endian") {
        // BADC
        result[0] = reg0_low;
        result[1] = reg0_high;
        result[2] = reg1_low;
        result[3] = reg1_high;
    } else if (order.toLower() == "mid-little-endian") {
        // CDAB
        result[0] = reg1_high;
        result[1] = reg1_low;
        result[2] = reg0_high;
        result[3] = reg0_low;
    } else {
        qDebug() << "Unknown byte order for 4 bytes:" << order << ". Using big-endian as default.";
        result[0] = reg0_high;
        result[1] = reg0_low;
        result[2] = reg1_high;
        result[3] = reg1_low;
    }
    
    return result;
}

QByteArray ModbusNode::createByteArray8Bytes(const QVector<quint16> &values, const QString &order)
{
    if (values.size() != 4) {
        qDebug() << "Invalid number of values for 8-byte conversion. Expected 4, got" << values.size();
        return QByteArray();
    }

    quint16 reg0 = values[0];
    quint16 reg1 = values[1];
    quint16 reg2 = values[2];
    quint16 reg3 = values[3];
    
    quint8 reg0_high = (reg0 >> 8) & 0xFF;
    quint8 reg0_low = reg0 & 0xFF;
    quint8 reg1_high = (reg1 >> 8) & 0xFF;
    quint8 reg1_low = reg1 & 0xFF;
    quint8 reg2_high = (reg2 >> 8) & 0xFF;
    quint8 reg2_low = reg2 & 0xFF;
    quint8 reg3_high = (reg3 >> 8) & 0xFF;
    quint8 reg3_low = reg3 & 0xFF;

    QByteArray result(8, 0);
    
    if (order.toLower() == "big-endian") {
        // ABCD EFGH
        result[0] = reg0_high;
        result[1] = reg0_low;
        result[2] = reg1_high;
        result[3] = reg1_low;
        result[4] = reg2_high;
        result[5] = reg2_low;
        result[6] = reg3_high;
        result[7] = reg3_low;
    } else if (order.toLower() == "little-endian") {
        // HGFE DCBA
        result[0] = reg3_low;
        result[1] = reg3_high;
        result[2] = reg2_low;
        result[3] = reg2_high;
        result[4] = reg1_low;
        result[5] = reg1_high;
        result[6] = reg0_low;
        result[7] = reg0_high;
    } else if (order.toLower() == "mid-big-endian") {
        // BADC FEHG
        result[0] = reg0_low;
        result[1] = reg0_high;
        result[2] = reg1_low;
        result[3] = reg1_high;
        result[4] = reg2_low;
        result[5] = reg2_high;
        result[6] = reg3_low;
        result[7] = reg3_high;
    } else if (order.toLower() == "mid-little-endian") {
        // CDAB GHEF
        result[0] = reg1_high;
        result[1] = reg1_low;
        result[2] = reg0_high;
        result[3] = reg0_low;
        result[4] = reg3_high;
        result[5] = reg3_low;
        result[6] = reg2_high;
        result[7] = reg2_low;
    } else {
        qDebug() << "Unknown byte order for 8 bytes:" << order << ". Using big-endian as default.";
        result[0] = reg0_high;
        result[1] = reg0_low;
        result[2] = reg1_high;
        result[3] = reg1_low;
        result[4] = reg2_high;
        result[5] = reg2_low;
        result[6] = reg3_high;
        result[7] = reg3_low;
    }
    
    return result;
}

// Data type conversion functions
bool ModbusNode::convertToBoolean(const QVector<quint16> &values)
{
    if (values.isEmpty()) return false;
    return values[0] != 0;
}

QByteArray ModbusNode::convertToBinary(const QVector<quint16> &values, int bits)
{
    QByteArray result;
    int totalBits = bits;
    int registersNeeded = (totalBits + 15) / 16;
    
    for (int i = 0; i < qMin(values.size(), registersNeeded); ++i) {
        quint16 reg = values[i];
        for (int bit = 0; bit < 16 && (i * 16 + bit) < totalBits; ++bit) {
            result.append((reg & (1 << bit)) ? 1 : 0);
        }
    }
    
    return result;
}

QString ModbusNode::convertToHex(const QVector<quint16> &values, int bits)
{
    QString result;
    int totalBits = bits;
    int registersNeeded = (totalBits + 15) / 16;
    
    for (int i = 0; i < qMin(values.size(), registersNeeded); ++i) {
        if (i > 0) result += " ";
        result += QString("%1").arg(values[i], 4, 16, QChar('0')).toUpper();
    }
    
    return result;
}

qint8 ModbusNode::convertToInt8(const QVector<quint16> &values, const QString &order)
{
    Q_UNUSED(order); // Order doesn't matter for single byte
    if (values.isEmpty()) return 0;
    return static_cast<qint8>(values[0] & 0xFF);
}

quint8 ModbusNode::convertToUInt8(const QVector<quint16> &values, const QString &order)
{
    Q_UNUSED(order); // Order doesn't matter for single byte
    if (values.isEmpty()) return 0;
    return static_cast<quint8>(values[0] & 0xFF);
}

qint16 ModbusNode::convertToInt16(const QVector<quint16> &values, const QString &order)
{
    QByteArray bytes = createByteArray2Bytes(values, order);
    if (bytes.size() != 2) return 0;
    
    qint16 value;
    std::memcpy(&value, bytes.constData(), 2);
    return value;
}

quint16 ModbusNode::convertToUInt16(const QVector<quint16> &values, const QString &order)
{
    QByteArray bytes = createByteArray2Bytes(values, order);
    if (bytes.size() != 2) return 0;
    
    quint16 value;
    std::memcpy(&value, bytes.constData(), 2);
    return value;
}

qint32 ModbusNode::convertToInt32(const QVector<quint16> &values, const QString &order)
{
    QByteArray bytes = createByteArray4Bytes(values, order);
    if (bytes.size() != 4) return 0;
    
    qint32 value;
    std::memcpy(&value, bytes.constData(), 4);
    return value;
}

quint32 ModbusNode::convertToUInt32(const QVector<quint16> &values, const QString &order)
{
    QByteArray bytes = createByteArray4Bytes(values, order);
    if (bytes.size() != 4) return 0;
    
    quint32 value;
    std::memcpy(&value, bytes.constData(), 4);
    return value;
}

qint64 ModbusNode::convertToInt64(const QVector<quint16> &values, const QString &order)
{
    QByteArray bytes = createByteArray8Bytes(values, order);
    if (bytes.size() != 8) return 0;
    
    qint64 value;
    std::memcpy(&value, bytes.constData(), 8);
    return value;
}

quint64 ModbusNode::convertToUInt64(const QVector<quint16> &values, const QString &order)
{
    QByteArray bytes = createByteArray8Bytes(values, order);
    if (bytes.size() != 8) return 0;
    
    quint64 value;
    std::memcpy(&value, bytes.constData(), 8);
    return value;
}

float ModbusNode::convertToFloat(const QVector<quint16> &values, const QString &order)
{
    QByteArray bytes = createByteArray4Bytes(values, order);
    if (bytes.size() != 4) return 0.0f;
    
    // Reverse the byte array for proper float interpretation
    QByteArray reversedBytes(4, 0);
    reversedBytes[0] = bytes[3];
    reversedBytes[1] = bytes[2];
    reversedBytes[2] = bytes[1];
    reversedBytes[3] = bytes[0];
    
    float value;
    std::memcpy(&value, reversedBytes.constData(), 4);
    return value;
}

double ModbusNode::convertToDouble(const QVector<quint16> &values, const QString &order)
{
    QByteArray bytes = createByteArray8Bytes(values, order);
    if (bytes.size() != 8) return 0.0;
    
    // Reverse the byte array for proper double interpretation
    QByteArray reversedBytes(8, 0);
    for (int i = 0; i < 8; ++i) {
        reversedBytes[i] = bytes[7 - i];
    }
    
    double value;
    std::memcpy(&value, reversedBytes.constData(), 8);
    return value;
}