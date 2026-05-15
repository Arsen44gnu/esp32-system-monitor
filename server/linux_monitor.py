#!/usr/bin/env python3
"""
Linux System Monitor - Server Script
Collects system metrics and sends them via UDP to ESP32-S3 display
"""

import json
import socket
import time
import sys
import logging
from datetime import datetime
import psutil

# ==================== CONFIGURATION ====================
ESP32_IP = "192.168.1.100"      # Change to your ESP32 IP address
ESP32_PORT = 8888               # Must match firmware UDP_SERVER_PORT
SEND_INTERVAL = 1.0             # Send data every 1 second
LOG_LEVEL = logging.INFO         # DEBUG, INFO, WARNING, ERROR
DISK_MOUNT = "/"                # Which disk to monitor (/, /dev/sda1, etc.)

# ==================== LOGGING SETUP ====================
def setup_logger():
    """Configure logging to console and optional file"""
    logger = logging.getLogger("LinuxMonitor")
    logger.setLevel(LOG_LEVEL)
    
    # Console handler
    console_handler = logging.StreamHandler(sys.stdout)
    console_handler.setLevel(LOG_LEVEL)
    
    # Formatter
    formatter = logging.Formatter(
        '[%(asctime)s] [%(levelname)-8s] %(message)s',
        datefmt='%Y-%m-%d %H:%M:%S'
    )
    console_handler.setFormatter(formatter)
    
    logger.addHandler(console_handler)
    return logger

logger = setup_logger()

# ==================== METRICS COLLECTION ====================
class SystemMetrics:
    """Collects and calculates system metrics"""
    
    def __init__(self):
        self.socket = None
        self.packet_count = 0
        self.error_count = 0
        self.init_socket()
    
    def init_socket(self):
        """Initialize UDP socket"""
        try:
            self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            logger.info(f"UDP socket created, target: {ESP32_IP}:{ESP32_PORT}")
        except Exception as e:
            logger.error(f"Failed to create socket: {e}")
            sys.exit(1)
    
    def get_cpu_usage(self):
        """Get overall CPU usage percentage"""
        try:
            cpu_percent = psutil.cpu_percent(interval=0.1)
            return round(cpu_percent, 1)
        except Exception as e:
            logger.warning(f"Failed to get CPU usage: {e}")
            return 0.0
    
    def get_memory_usage(self):
        """Get RAM usage percentage"""
        try:
            memory = psutil.virtual_memory()
            return round(memory.percent, 1)
        except Exception as e:
            logger.warning(f"Failed to get memory usage: {e}")
            return 0.0
    
    def get_disk_usage(self):
        """Get disk usage percentage for specified mount"""
        try:
            disk = psutil.disk_usage(DISK_MOUNT)
            return round(disk.percent, 1)
        except Exception as e:
            logger.warning(f"Failed to get disk usage: {e}")
            return 0.0
    
    def get_cpu_temperature(self):
        """Get CPU temperature in Celsius"""
        try:
            # Try psutil temperatures first
            temps = psutil.sensors_temperatures()
            
            if not temps:
                logger.debug("No temperature sensors found via psutil")
                return self._get_temp_from_sysfs()
            
            # Look for common CPU temperature sensor names
            for sensor_name, readings in temps.items():
                if any(x in sensor_name.lower() for x in ['coretemp', 'k10temp', 'thermal', 'cpu']):
                    if readings:
                        temp = readings[0].current
                        return round(temp, 1)
            
            # Fallback to first available sensor
            for sensor_name, readings in temps.items():
                if readings:
                    temp = readings[0].current
                    logger.debug(f"Using temperature from {sensor_name}: {temp}°C")
                    return round(temp, 1)
            
            # Last resort: read from sysfs
            return self._get_temp_from_sysfs()
            
        except Exception as e:
            logger.warning(f"Failed to get CPU temperature: {e}")
            return 0.0
    
    def _get_temp_from_sysfs(self):
        """Fallback: read temperature directly from /sys/class/thermal/"""
        try:
            with open('/sys/class/thermal/thermal_zone0/temp', 'r') as f:
                temp_millidegrees = int(f.read().strip())
                temp_celsius = temp_millidegrees / 1000.0
                return round(temp_celsius, 1)
        except Exception as e:
            logger.debug(f"Failed to read temperature from sysfs: {e}")
            return 0.0
    
    def collect_metrics(self):
        """Collect all system metrics into dictionary"""
        metrics = {
            "timestamp": int(time.time()),
            "cpu_usage": self.get_cpu_usage(),
            "memory_usage": self.get_memory_usage(),
            "disk_usage": self.get_disk_usage(),
            "cpu_temperature": self.get_cpu_temperature(),
        }
        return metrics
    
    def send_metrics(self, metrics):
        """Send metrics as JSON via UDP"""
        try:
            json_data = json.dumps(metrics, separators=(',', ':'))
            
            self.socket.sendto(
                json_data.encode('utf-8'),
                (ESP32_IP, ESP32_PORT)
            )
            
            self.packet_count += 1
            logger.debug(
                f"[Packet #{self.packet_count}] "
                f"CPU: {metrics['cpu_usage']}%, "
                f"Memory: {metrics['memory_usage']}%, "
                f"Disk: {metrics['disk_usage']}%, "
                f"Temp: {metrics['cpu_temperature']}°C"
            )
            
        except socket.timeout:
            logger.warning("UDP send timeout")
            self.error_count += 1
        except OSError as e:
            if self.error_count == 0:
                logger.warning(f"UDP send failed: {e}")
            self.error_count += 1
            if self.error_count > 10:
                logger.error(f"Too many UDP errors ({self.error_count}), is ESP32 reachable?")
                self.error_count = 0
        except Exception as e:
            logger.error(f"Unexpected error while sending: {e}")
            self.error_count += 1
    
    def run(self):
        """Main loop - collect and send metrics"""
        logger.info(f"Starting system monitor (interval: {SEND_INTERVAL}s)")
        logger.info(f"Monitoring disk: {DISK_MOUNT}")
        logger.info("Press Ctrl+C to stop")
        
        try:
            while True:
                start_time = time.time()
                
                # Collect metrics
                metrics = self.collect_metrics()
                
                # Send to ESP32
                self.send_metrics(metrics)
                
                # Calculate sleep duration
                elapsed = time.time() - start_time
                sleep_time = max(0, SEND_INTERVAL - elapsed)
                
                time.sleep(sleep_time)
                
        except KeyboardInterrupt:
            logger.info("\nShutdown requested by user")
        except Exception as e:
            logger.error(f"Fatal error: {e}", exc_info=True)
            sys.exit(1)
        finally:
            self.cleanup()
    
    def cleanup(self):
        """Clean up and close socket"""
        if self.socket:
            try:
                self.socket.close()
            except Exception as e:
                logger.warning(f"Error closing socket: {e}")
        
        logger.info(f"Monitor stopped. Packets sent: {self.packet_count}, Errors: {self.error_count}")

# ==================== MAIN ENTRY POINT ====================
def main():
    """Entry point"""
    logger.info("=" * 60)
    logger.info("ESP32-S3 Linux Server Monitor - Python UDP Client")
    logger.info("=" * 60)
    
    # Check if running on Linux
    if sys.platform not in ['linux', 'linux2']:
        logger.warning(f"Warning: Running on {sys.platform}, some features may not work")
    
    # Check if ESP32 is reachable (optional)
    logger.info(f"Target ESP32: {ESP32_IP}:{ESP32_PORT}")
    
    # Create and run monitor
    monitor = SystemMetrics()
    monitor.run()

if __name__ == "__main__":
    main()
