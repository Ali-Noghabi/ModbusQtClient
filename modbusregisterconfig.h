#ifndef MODBUSREGISTERCONFIG_H
#define MODBUSREGISTERCONFIG_H

#include <QString>

struct ModbusRegisterConfig
{
    int device; // The ID of the device or unit
    QString addressType; // The type of address (e.g., "0X" for the Coils, "3x" for the Holding Registers)
    int address; // The specific address to access
    QString format; // The data format (supported: boolean, binary, hex8, hex16, hex32, hex64, dec8, u-dec8, dec16, u-dec16, dec32, u-dec32, dec64, u-dec64, float, double, string, byte-array)
    int period; // The refresh period in milliseconds
    QString registerOrder;// The order of registers ("big-endian","little-endian","mid-big-endian","mid-little-endian")
    int divider; // The value to scale the data
    int count; // The number of registers to read for certain formats ("string", "byte array")
    QString pkey;
    // Constructor
    ModbusRegisterConfig(int d, const QString &at, int a, const QString &f,
                         int p, const QString &ro, int div, int c = -1):
        device(d), addressType(at), address(a), format(f),
        period(p), divider(div)
    {
        pkey = QString::number(device) + "." + at + QString::number(a);
        registerOrder = ro;
        
        // Set count based on format
        if ((f == "boolean") || (f == "dec8") || (f == "u-dec8") || 
            (f == "dec16") || (f == "u-dec16") || (f == "hex8") || (f == "hex16"))
        {
            count = 1;
        }
        else if ((f == "dec32") || (f == "u-dec32") || (f == "float") || (f == "hex32"))
        {
            count = 2;
        }
        else if ((f == "dec64") || (f == "u-dec64") || (f == "double") || (f == "hex64"))
        {
            count = 4;
        }
        else if ((f == "binary") || (f == "byte-array") || (f == "string"))
        {
            count = c;  // Use provided count for variable length formats
        }
        else
        {
            count = -1;  // Invalid format
        }
    }
    // Function to check if any variable is "empty"
    bool isEmpty() const
    {
        return device == -1 || addressType.isEmpty()
               || address == -1 || format.isEmpty()
               || period == -1 || divider == -1 || count == -1;
    }
};

#endif // MODBUSREGISTERCONFIG_H