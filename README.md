# Qt Modbus TCP Client

A comprehensive Qt-based Modbus TCP client application that handles multiple devices, efficient register batching, automatic reconnection, and data processing for real-time monitoring and charting.

## Features

- **Multi-Device Support**: Connect to and monitor multiple Modbus devices simultaneously
- **Efficient Batching**: Automatically groups consecutive registers for optimal read operations
- **Automatic Reconnection**: Handles connection loss with intelligent retry logic
- **Flexible Data Formats**: Support for various data types including integers, floats, strings, and byte arrays
- **Real-time Processing**: Queued read requests with configurable polling periods
- **Data Pipeline**: Built-in data processing and charting data preparation
- **Error Handling**: Comprehensive error handling with retry mechanisms

## Architecture

### Core Components

1. **ModbusConnection**: Manages TCP connections with automatic reconnection
2. **ModbusNode**: Handles register batching, queuing, and read operations
3. **DataProcessor**: Processes and buffers data for charting applications
4. **ModbusManager**: Orchestrates the entire system

### Supported Address Types

- **0X**: Coils (Function Code 01)
- **1X**: Discrete Inputs (Function Code 02)
- **3X**: Input Registers (Function Code 04)
- **4X**: Holding Registers (Function Code 03)

### Supported Data Formats

- **Integers**: dec8, u-dec8, dec16, u-dec16, dec32, u-dec32, dec64, u-dec64
- **Floating Point**: float, double
- **Strings**: string (variable length)
- **Binary**: byte-array, dec8 (bit access)

## Building

### Prerequisites

- Qt 5 or Qt 6 with Core and SerialBus modules
- CMake 3.16 or higher
- C++17 compatible compiler

### Build Steps

```bash
mkdir build
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make
```

## Configuration

The application uses JSON configuration files. Example configuration is provided in `modbus_config.json`:

```json
{
    "connection": {
        "host": "127.0.0.1",
        "port": 502
    },
    "registers": [
        {
            "device": 1,
            "addressType": "4X",
            "address": 40001,
            "format": "dec16",
            "period": 1000,
            "registerOrder": "big-endian",
            "divider": 1,
            "count": 1
        }
    ]
}
```

### Configuration Parameters

- **device**: Modbus device/slave ID
- **addressType**: Register type (0X, 1X, 3X, 4X)
- **address**: Register address
- **format**: Data format for parsing
- **period**: Polling interval in milliseconds
- **registerOrder**: Endianness (big-endian, little-endian, mid-big-endian, mid-little-endian)
- **divider**: Scaling factor for the read value
- **count**: Number of registers for string/byte-array formats

## Usage

### Running the Application

```bash
# Use default configuration
./testModbusClient

# Use custom configuration file
./testModbusClient /path/to/config.json
```

### Example Output

```
[2024-01-15 10:30:45.123] 1.4X40001 = 1234
[2024-01-15 10:30:45.124] 1.4X40002 = 5678
[2024-01-15 10:30:45.125] 1.4X40003 = 123456
[2024-01-15 10:30:45.126] 2.4X40010 = "Temperature Sensor"
```

## Integration with Charting

The DataProcessor class provides ready-to-use chart data through the `chartDataReady` signal:

```cpp
connect(dataProcessor, &DataProcessor::chartDataReady, 
        this, [](const QString &pkey, const QList<QDateTime> &timestamps, const QList<QVariant> &values) {
    // Update your chart with timestamps and values
    updateChart(pkey, timestamps, values);
});
```

## Error Handling

The application includes comprehensive error handling:

- **Connection Errors**: Automatic reconnection with exponential backoff
- **Read Errors**: Retry logic with configurable maximum attempts
- **Data Errors**: Graceful handling of malformed data
- **Timeout Handling**: Configurable timeouts for all operations

## Performance Features

- **Batching**: Automatically combines consecutive registers to minimize network traffic
- **Queuing**: Intelligent request scheduling based on polling periods
- **Buffering**: Configurable data buffers for smooth charting
- **Threading**: Non-blocking operations using Qt's event loop

## License

This project is provided as-is for educational and development purposes.