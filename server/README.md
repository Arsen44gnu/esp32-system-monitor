# Linux System Monitor - ESP32 UDP Server

This Python script collects Linux system metrics and sends them via UDP to an ESP32-S3 display controller.

## **Installation**

### Prerequisites
- Python 3.7+
- Linux operating system
- ESP32-S3 running the firmware from this project
- Both devices on the same network

### Setup

```bash
# Navigate to server directory
cd server/

# Install dependencies
pip3 install -r requirements.txt
```

## **Configuration**

Edit `linux_monitor.py` and change these parameters:

```python
ESP32_IP = "192.168.1.100"      # Your ESP32 IP address
ESP32_PORT = 8888               # Must match firmware UDP_SERVER_PORT
SEND_INTERVAL = 1.0             # Seconds between updates
DISK_MOUNT = "/"                # Which disk to monitor
LOG_LEVEL = logging.INFO        # DEBUG, INFO, WARNING, ERROR
```

## **Usage**

```bash
# Make executable
chmod +x linux_monitor.py

# Run
python3 linux_monitor.py
```

### Expected Output

```
[2026-05-14 21:10:15] [INFO    ] ===========================================
[2026-05-14 21:10:15] [INFO    ] ESP32-S3 Linux Server Monitor - Python UDP Client
[2026-05-14 21:10:15] [INFO    ] ===========================================
[2026-05-14 21:10:15] [INFO    ] UDP socket created, target: 192.168.1.100:8888
[2026-05-14 21:10:15] [INFO    ] Starting system monitor (interval: 1.0s)
[2026-05-14 21:10:15] [INFO    ] Monitoring disk: /
[2026-05-14 21:10:15] [INFO    ] Press Ctrl+C to stop
[2026-05-14 21:10:16] [DEBUG   ] [Packet #1] CPU: 25.5%, Memory: 62.1%, Disk: 45.2%, Temp: 72.3°C
[2026-05-14 21:10:17] [DEBUG   ] [Packet #2] CPU: 28.0%, Memory: 62.3%, Disk: 45.2%, Temp: 72.8°C
```

## **JSON Format Sent to ESP32**

```json
{
  "timestamp": 1715705415,
  "cpu_usage": 25.5,
  "memory_usage": 62.1,
  "disk_usage": 45.2,
  "cpu_temperature": 72.3
}
```

## **Troubleshooting**

### ESP32 not receiving data
- Ensure ESP32 is on the same network
- Verify IP address and port are correct
- Check firewall rules on Linux server
- Enable DEBUG logging: `LOG_LEVEL = logging.DEBUG`

### Temperature not detected
The script tries multiple methods:
1. psutil.sensors_temperatures()
2. /sys/class/thermal/thermal_zone0/temp
3. Defaults to 0.0°C if no sensor found

For custom temperature sensor paths, edit `get_cpu_temperature()` method.

### High CPU usage
- Increase `SEND_INTERVAL` (e.g., 2.0 or 5.0 seconds)
- Reduce `LOG_LEVEL` from DEBUG to INFO

## **Systemd Service (Optional)**

To run as background service:

```bash
sudo nano /etc/systemd/system/esp32-monitor.service
```

```ini
[Unit]
Description=ESP32 System Monitor
After=network-online.target
Wants=network-online.target

[Service]
Type=simple
User=pi
WorkingDirectory=/home/pi/esp32-project/server
ExecStart=/usr/bin/python3 /home/pi/esp32-project/server/linux_monitor.py
Restart=always
RestartSec=10

[Install]
WantedBy=multi-user.target
```

Then:
```bash
sudo systemctl daemon-reload
sudo systemctl enable esp32-monitor
sudo systemctl start esp32-monitor
sudo systemctl status esp32-monitor
```

## **License**

MIT
