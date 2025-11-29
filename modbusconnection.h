#ifndef MODBUSCONNECTION_H
#define MODBUSCONNECTION_H

#include <QObject>
#include <QModbusTcpClient>
#include <QTimer>
#include <QHostAddress>

class ModbusConnection : public QObject
{
    Q_OBJECT

public:
    explicit ModbusConnection(const QString &host, int port, QObject *parent = nullptr);
    ~ModbusConnection();

    void connectToServer();
    void disconnectFromServer();
    bool isConnected() const;
    QString getHost() const;
    int getPort() const;
    QModbusClient* getModbusClient() const;

signals:
    void connectionStateChanged(bool connected);
    void connectionErrorOccurred(const QString &error);
    void reconnectionFailed();

private slots:
    void onStateChanged();
    void onErrorOccurred(QModbusDevice::Error error);
    void attemptReconnect();

private:
    QModbusTcpClient *m_modbusClient;
    QString m_host;
    int m_port;
    QTimer *m_reconnectTimer;
    int m_reconnectAttempts;
    static const int MAX_RECONNECT_ATTEMPTS = 3;
    static const int RECONNECT_INTERVAL = 5000; // 5 seconds
};

#endif // MODBUSCONNECTION_H