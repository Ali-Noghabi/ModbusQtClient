#include "modbusconnection.h"
#include <QDebug>
#include <QVariant>

ModbusConnection::ModbusConnection(const QString &host, int port, QObject *parent):
    QObject(parent)
    , m_modbusClient(new QModbusTcpClient(this))
    , m_host(host)
    , m_port(port)
    , m_reconnectTimer(new QTimer(this))
    , m_reconnectAttempts(0)
{
    // Configure the Modbus TCP client
    m_modbusClient->setConnectionParameter(QModbusDevice::NetworkPortParameter, QVariant(port));
    m_modbusClient->setConnectionParameter(QModbusDevice::NetworkAddressParameter, QVariant(host));

    // Set timeout to 5 seconds
    m_modbusClient->setTimeout(5000);
    m_modbusClient->setNumberOfRetries(3);

    // Connect signals
    connect(m_modbusClient, &QModbusClient::stateChanged,
            this, &ModbusConnection::onStateChanged);
    connect(m_modbusClient, &QModbusClient::errorOccurred,
            this, &ModbusConnection::onErrorOccurred);
    connect(m_reconnectTimer, &QTimer::timeout,
            this, &ModbusConnection::attemptReconnect);

    // Configure reconnect timer
    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(RECONNECT_INTERVAL);

    qDebug() << "ModbusConnection created for" << host << ":" << port;
}

ModbusConnection::~ModbusConnection()
{
    disconnectFromServer();
}

void  ModbusConnection::connectToServer()
{
    if (m_modbusClient->state() == QModbusDevice::ConnectedState)
    {
        qDebug() << "Already connected to Modbus server";

        return;
    }

    qDebug() << "Connecting to Modbus server at" << m_host << ":" << m_port;

    if (!m_modbusClient->connectDevice())
    {
        qDebug() << "Failed to initiate connection to Modbus server";

        emit  connectionErrorOccurred("Failed to initiate connection");
    }
}

void  ModbusConnection::disconnectFromServer()
{
    if (m_reconnectTimer->isActive())
    {
        m_reconnectTimer->stop();
    }

    if (m_modbusClient->state() == QModbusDevice::ConnectedState)
    {
        qDebug() << "Disconnecting from Modbus server";
        m_modbusClient->disconnectDevice();
    }

    m_reconnectAttempts = 0;
}

bool  ModbusConnection::isConnected() const
{
    return m_modbusClient->state() == QModbusDevice::ConnectedState;
}

QString  ModbusConnection::getHost() const
{
    return m_host;
}

int  ModbusConnection::getPort() const
{
    return m_port;
}

QModbusClient * ModbusConnection::getModbusClient() const
{
    return m_modbusClient;
}

void  ModbusConnection::onStateChanged()
{
    QModbusDevice::State  state     = m_modbusClient->state();
    bool                  connected = (state == QModbusDevice::ConnectedState);

    qDebug() << "Modbus connection state changed to:" << state;

    if (connected)
    {
        m_reconnectAttempts = 0;

        if (m_reconnectTimer->isActive())
        {
            m_reconnectTimer->stop();
        }
    }
    else if ((state == QModbusDevice::UnconnectedState) && (m_reconnectAttempts == 0))
    {
        // Connection lost unexpectedly, start reconnection attempts
        qDebug() << "Connection lost, starting reconnection attempts";
        m_reconnectTimer->start();
    }

    emit  connectionStateChanged(connected);
}

void  ModbusConnection::onErrorOccurred(QModbusDevice::Error error)
{
    QString  errorString;

    switch (error)
    {
    case QModbusDevice::ConnectionError:
        errorString = "Connection error";
        break;
    case QModbusDevice::ProtocolError:
        errorString = "Protocol error";
        break;
    case QModbusDevice::ReplyAbortedError:
        errorString = "Reply aborted error";
        break;
    case QModbusDevice::TimeoutError:
        errorString = "Timeout error";
        break;
    default:
        errorString = "Unknown error";
        break;
    }

    qDebug() << "Modbus error occurred:" << errorString;

    emit  connectionErrorOccurred(errorString);
}

void  ModbusConnection::attemptReconnect()
{
    if (m_reconnectAttempts >= MAX_RECONNECT_ATTEMPTS)
    {
        qDebug() << "Maximum reconnection attempts reached, giving up";

        emit  reconnectionFailed();

        return;
    }

    m_reconnectAttempts++;
    qDebug() << "Attempting reconnection" << m_reconnectAttempts << "of" << MAX_RECONNECT_ATTEMPTS;

    if (m_modbusClient->state() != QModbusDevice::ConnectedState)
    {
        if (!m_modbusClient->connectDevice())
        {
            qDebug() << "Reconnection attempt failed";

            if (m_reconnectAttempts < MAX_RECONNECT_ATTEMPTS)
            {
                m_reconnectTimer->start();
            }
            else
            {
                emit  reconnectionFailed();
            }
        }
    }
}
