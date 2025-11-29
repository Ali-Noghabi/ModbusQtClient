#include <QCoreApplication>
#include <QDebug>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <iostream>

#include "modbusconnection.h"
#include "modbusnode.h"
#include "dataprocessor.h"

class ModbusManager: public QObject
{
    Q_OBJECT

public:
    explicit ModbusManager(QObject *parent = nullptr);

    ~ModbusManager();

    bool  loadConfiguration(const QString &filename);

    void  start();

    void  stop();

private slots:
    void  onDataReceived(const QString &pkey, const QVariant &value);

    void  onDataUpdated(const QString &pkey, const QVariant &value);

    void  onChartDataReady(const QString &pkey, const QList<QDateTime> &timestamps, const QList<QVariant> &values);

    void  onConnectionStateChanged(bool connected);

    void  onErrorOccurred(const QString &error);

    void  onReconnectionFailed();

private:
    void  createExampleConfigs();

    void  printDataToConsole(const QString &pkey, const QVariant &value);

private:
    ModbusConnection            *m_connection;
    ModbusNode                  *m_node;
    DataProcessor               *m_dataProcessor;
    QList<ModbusRegisterConfig>  m_configs;
    bool                         m_isRunning;
};

ModbusManager::ModbusManager(QObject *parent):
    QObject(parent)
    , m_connection(nullptr)
    , m_node(nullptr)
    , m_dataProcessor(nullptr)
    , m_isRunning(false)
{
    qDebug() << "ModbusManager created";
}

ModbusManager::~ModbusManager()
{
    stop();
}

bool  ModbusManager::loadConfiguration(const QString &filename)
{
    // Try to load from JSON file
    QFile  file(filename);

    if (!file.open(QIODevice::ReadOnly))
    {
        qDebug() << "Could not open configuration file:" << filename;
        qDebug() << "Creating example configuration...";
        createExampleConfigs();

        return true;
    }

    QByteArray     data = file.readAll();
    QJsonDocument  doc  = QJsonDocument::fromJson(data);

    if (!doc.isObject())
    {
        qDebug() << "Invalid JSON configuration file";
        createExampleConfigs();

        return true;
    }

    QJsonObject  root = doc.object();

    // Parse connection info
    QJsonObject  connectionObj = root["connection"].toObject();
    QString      host          = connectionObj["host"].toString("127.0.0.1");
    int          port          = connectionObj["port"].toInt(502);

    // Parse register configurations
    QJsonArray  registersArray = root["registers"].toArray();

    m_configs.clear();

    for (const QJsonValue &value : registersArray)
    {
        QJsonObject           regObj        = value.toObject();
        int                   device        = regObj["device"].toInt();
        QString               addressType   = regObj["addressType"].toString();
        int                   address       = regObj["address"].toInt();
        QString               format        = regObj["format"].toString();
        int                   period        = regObj["period"].toInt();
        QString               registerOrder = regObj["registerOrder"].toString("big-endian");
        int                   divider       = regObj["divider"].toInt(1);
        int                   count         = regObj["count"].toInt(-1);
        ModbusRegisterConfig  config(device, addressType, address, format, period, registerOrder, divider, count);

        if (!config.isEmpty())
        {
            m_configs.append(config);
        }
    }

    // Create connection
    m_connection = new ModbusConnection(host, port, this);

    qDebug() << "Configuration loaded:" << m_configs.size() << "registers for" << host << ":" << port;

    return true;
}

void  ModbusManager::start()
{
    if (m_isRunning)
    {
        qDebug() << "ModbusManager already running";

        return;
    }

    if (!m_connection)
    {
        qDebug() << "No connection configured";

        return;
    }

    // Create data processor
    m_dataProcessor = new DataProcessor(this);
    m_dataProcessor->setMaxDataPoints(50); // Keep last 50 data points for charting

    // Create modbus node
    m_node = new ModbusNode(m_connection, this);
    m_node->setRegisterConfigs(m_configs);

    // Connect signals
    connect(m_node, &ModbusNode::dataReceived, this, &ModbusManager::onDataReceived);
    connect(m_node, &ModbusNode::errorOccurred, this, &ModbusManager::onErrorOccurred);
    connect(m_connection, &ModbusConnection::connectionStateChanged, this, &ModbusManager::onConnectionStateChanged);
    connect(m_connection, &ModbusConnection::connectionErrorOccurred, this, &ModbusManager::onErrorOccurred);
    connect(m_connection, &ModbusConnection::reconnectionFailed, this, &ModbusManager::onReconnectionFailed);

    connect(m_dataProcessor, &DataProcessor::dataUpdated, this, &ModbusManager::onDataUpdated);
    connect(m_dataProcessor, &DataProcessor::chartDataReady, this, &ModbusManager::onChartDataReady);

    // Connect to server
    m_connection->connectToServer();

    m_isRunning = true;
    qDebug() << "ModbusManager started";
}

void  ModbusManager::stop()
{
    if (!m_isRunning)
    {
        return;
    }

    if (m_node)
    {
        m_node->stopPolling();
        m_node->deleteLater();
        m_node = nullptr;
    }

    if (m_connection)
    {
        m_connection->disconnectFromServer();
        m_connection->deleteLater();
        m_connection = nullptr;
    }

    if (m_dataProcessor)
    {
        m_dataProcessor->deleteLater();
        m_dataProcessor = nullptr;
    }

    m_isRunning = false;
    qDebug() << "ModbusManager stopped";
}

void  ModbusManager::onDataReceived(const QString &pkey, const QVariant &value)
{
    // Forward to data processor
    if (m_dataProcessor)
    {
        m_dataProcessor->onDataReceived(pkey, value);
    }
}

void  ModbusManager::onDataUpdated(const QString &pkey, const QVariant &value)
{
    // Simple console output for demonstration
    printDataToConsole(pkey, value);
}

void  ModbusManager::onChartDataReady(const QString &pkey, const QList<QDateTime> &timestamps, const QList<QVariant> &values)
{
    // This would typically update charts in a GUI application
    // For console demo, just show the latest chart data count
    if (!values.isEmpty())
    {
        // qDebug() << "Chart data ready for" << pkey << ":" << values.size() << "points, latest:" << values.last();
    }
}

void  ModbusManager::onConnectionStateChanged(bool connected)
{
    qDebug() << "Connection state changed:" << (connected ? "Connected" : "Disconnected");

    if (connected && m_node)
    {
        qDebug() << "Connection established, starting polling in 1 second...";
        // Start polling when connected
        QTimer::singleShot(1000, [this]()
        {
            qDebug() << "Timer triggered, checking node...";

            if (m_node)
            {
                qDebug() << "Node exists, calling startPolling...";
                m_node->startPolling();
                qDebug() << "startPolling called";
            }
            else
            {
                qDebug() << "Node is null!";
            }
        });
    }
    else
    {
        qDebug() << "Not connected or no node, not starting polling";
    }
}

void  ModbusManager::onErrorOccurred(const QString &error)
{
    qDebug() << "Error occurred:" << error;
}

void  ModbusManager::onReconnectionFailed()
{
    qDebug() << "Reconnection failed - giving up";
}

void  ModbusManager::createExampleConfigs()
{
    // Example register configurations for demonstration
    m_configs.clear();

    // Device 1 - All supported data types with different endianness
    // Boolean types
    // m_configs.append(ModbusRegisterConfig(1, "4X", 1, "boolean", 1000, "big-endian", 1));

    // Binary types
    // m_configs.append(ModbusRegisterConfig(1, "4X", 2, "binary", 1000, "big-endian", 1, 16));  // 16 bits

    //// Hexadecimal types
    // m_configs.append(ModbusRegisterConfig(1, "4X", 3, "hex8", 1000, "big-endian", 1));    // 8-bit hex
    // m_configs.append(ModbusRegisterConfig(1, "4X", 4, "hex16", 1000, "big-endian", 1));   // 16-bit hex
    // m_configs.append(ModbusRegisterConfig(1, "4X", 5, "hex32", 1000, "big-endian", 1));   // 32-bit hex
    // m_configs.append(ModbusRegisterConfig(1, "4X", 7, "hex64", 1000, "big-endian", 1));   // 64-bit hex (4 registers)

    //// Signed integers
    // m_configs.append(ModbusRegisterConfig(1, "4X", 11, "dec8", 1000, "big-endian", 1));
    // m_configs.append(ModbusRegisterConfig(1, "4X", 12, "dec16", 1000, "big-endian", 1));
    // m_configs.append(ModbusRegisterConfig(1, "4X", 13, "dec32", 1000, "little-endian", 1));
    // m_configs.append(ModbusRegisterConfig(1, "4X", 15, "dec64", 1000, "mid-big-endian", 1));

    //// Unsigned integers
    // m_configs.append(ModbusRegisterConfig(1, "4X", 19, "u-dec8", 1000, "big-endian", 1));
    // m_configs.append(ModbusRegisterConfig(1, "4X", 20, "u-dec16", 1000, "little-endian", 1));
    // m_configs.append(ModbusRegisterConfig(1, "4X", 21, "u-dec32", 1000, "mid-big-endian", 1));
    // m_configs.append(ModbusRegisterConfig(1, "4X", 23, "u-dec64", 1000, "mid-little-endian", 1));

    // Floating point types
    m_configs.append(ModbusRegisterConfig(1, "4X", 27, "float", 1000, "big-endian", 1));
    m_configs.append(ModbusRegisterConfig(1, "4X", 29, "float", 1000, "little-endian", 1));
    m_configs.append(ModbusRegisterConfig(1, "4X", 31, "float", 1000, "mid-little-endian", 1));
    m_configs.append(ModbusRegisterConfig(1, "4X", 33, "float", 1000, "mid-big-endian", 1));
    // m_configs.append(ModbusRegisterConfig(1, "4X", 31, "double", 1000, "big-endian", 1));
    // m_configs.append(ModbusRegisterConfig(1, "4X", 35, "double", 1000, "mid-little-endian", 1));

    //// String and byte array
    // m_configs.append(ModbusRegisterConfig(1, "4X", 43, "string", 2000, "big-endian", 1, 10));  // 10 registers (20 bytes)
    // m_configs.append(ModbusRegisterConfig(1, "4X", 53, "byte-array", 2000, "big-endian", 1, 5)); // 5 registers (10 bytes)

    //// Device 2 - Test different address types
    //// Coils (0X)
    // m_configs.append(ModbusRegisterConfig(2, "0X", 1, "boolean", 1000, "big-endian", 1));
    // m_configs.append(ModbusRegisterConfig(2, "0X", 8, "binary", 1000, "big-endian", 1, 8));   // 8 bits

    //// Discrete Inputs (1X)
    // m_configs.append(ModbusRegisterConfig(2, "1X", 1, "boolean", 1000, "big-endian", 1));
    // m_configs.append(ModbusRegisterConfig(2, "1X", 9, "dec16", 1000, "big-endian", 1));

    // Input Registers (3X)
    // m_configs.append(ModbusRegisterConfig(2, "3X", 1, "u-dec16", 1000, "big-endian", 1));
    // m_configs.append(ModbusRegisterConfig(2, "3X", 2, "float", 1000, "little-endian", 1));
    // m_configs.append(ModbusRegisterConfig(2, "3X", 4, "string", 2000, "big-endian", 1, 8));   // 8 registers

    // Create default connection
    m_connection = new ModbusConnection("127.0.0.1", 1502, this);

    qDebug() << "Created example configuration with" << m_configs.size() << "registers";
    qDebug() << "Supported formats: boolean, binary, hex8/16/32/64, dec8/16/32/64, u-dec8/16/32/64, float, double, string, byte-array";
}

void  ModbusManager::printDataToConsole(const QString &pkey, const QVariant &value)
{
    QString  timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz");
    QString  valueStr;

    if (value.type() == QMetaType::Double)
    {
        valueStr = QString::number(value.toDouble(), 'f', 3);
    }
    else if (value.type() == QMetaType::QString)
    {
        valueStr = "\"" + value.toString() + "\"";
    }
    else if (value.type() == QMetaType::QByteArray)
    {
        QByteArray   ba = value.toByteArray();
        QStringList  hexValues;

        for (char byte : ba)
        {
            hexValues << QString("%1").arg(static_cast<quint8>(byte), 2, 16, QChar('0')).toUpper();
        }

        valueStr = "0x[" + hexValues.join(" ") + "]";
    }
    else
    {
        valueStr = value.toString();
    }

    qDebug().noquote() << QString("[%1] %2 = %3").arg(timestamp, pkey, valueStr);
}

int  main(int argc, char *argv[])
{
    QCoreApplication  app(argc, argv);

    qDebug() << "Qt Modbus TCP Client starting...";
    qDebug() << "Qt version:" << QT_VERSION_STR;

    ModbusManager  manager;

    // Load configuration (try to load from file, otherwise use example)
    QString  configFile = "modbus_config.json";

    if (argc > 1)
    {
        configFile = argv[1];
    }

    manager.loadConfiguration(configFile);

    // Start the manager
    manager.start();

    // Set up a timer to run the event loop
    QTimer::singleShot(60000, [&app]()
    {
        qDebug() << "Application timeout - exiting after 60 seconds";
        app.quit();
    });

    qDebug() << "Application running... Press Ctrl+C to exit or wait 60 seconds for auto-quit";

    int  result = app.exec();

    qDebug() << "Application finished with code:" << result;

    return result;
}

#include "main.moc"
