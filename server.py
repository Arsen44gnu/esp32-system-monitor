import psutil
import socket
import json
import time
import datetime
import math

# Configuration
ESP32_IP = "192.168.0.221"  # REPLACE WITH YOUR ESP32 IP ADDRESS
UDP_PORT = 8888
UPDATE_INTERVAL = 1.0       # Update interval in seconds

def get_cpu_temp():
    """Attempt to read CPU temperature using psutil or fallback to 0"""
    try:
        temps = psutil.sensors_temperatures()
        # Common keys for CPU temp on Linux/Windows
        for name in ['coretemp', 'k10temp', 'cpu_thermal', 'acpitz']:
            if name in temps:
                return round(temps[name][0].current)
    except Exception:
        pass
    
    # Try reading directly from sysfs (Linux Raspberry Pi / Some desktops)
    try:
        with open("/sys/class/thermal/thermal_zone0/temp", "r") as f:
            temp_str = f.read().strip()
            return round(int(temp_str) / 1000.0)
    except Exception:
        pass
        
    return 45 # Default mock temperature if reading fails

def get_gpu_info():
    """Mock GPU data (psutil doesn't natively read GPU stats, usually requires pynvml or gpustat)"""
    return {
        "gpu": 30 + int(10 * math.sin(time.time())), # Fake usage
        "gpu_temp": 50 + int(5 * math.sin(time.time() / 2)),
        "gpu_clock": 1800
    }

def main():
    print(f"Starting System Monitor Server. Sending to {ESP32_IP}:{UDP_PORT} every {UPDATE_INTERVAL}s")
    
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    
    while True:
        try:
            # 1. CPU
            cpu_usage = round(psutil.cpu_percent(interval=None))
            cpu_temp = get_cpu_temp()
            cpu_freq = psutil.cpu_freq()
            cpu_clock = round(cpu_freq.current) if cpu_freq else 3000
            
            # 2. RAM
            ram = psutil.virtual_memory()
            ram_usage = round(ram.percent)
            
            # 3. Disk (Root/C:)
            # For Windows it's usually C:\, for Linux it's /
            path = "C:\\" if psutil.WINDOWS else "/"
            try:
                disk = psutil.disk_usage(path)
                disk_usage = round(disk.percent)
            except Exception:
                disk_usage = 0
            
            # 4. GPU (Mocked for now)
            gpu_info = get_gpu_info()
            
            # 5. Date & Time
            now = datetime.datetime.now()
            
            # Build JSON payload matching exactly what the ESP32 expects
            payload = {
                "cpu": cpu_usage,
                "cpu_temp": cpu_temp,
                "cpu_clock": cpu_clock,
                
                "gpu": gpu_info["gpu"],
                "gpu_temp": gpu_info["gpu_temp"],
                "gpu_clock": gpu_info["gpu_clock"],
                
                "ram": ram_usage,
                "hdd": disk_usage,
                "hdd_temp": 35, # Hard disks rarely have easily exposed temps without smartctl
                
                "date": now.strftime("%Y.%m.%d"),
                "time": now.strftime("%H:%M")
            }
            
            json_str = json.dumps(payload)
            print(f"Sending: {json_str}")
            
            sock.sendto(json_str.encode('utf-8'), (ESP32_IP, UDP_PORT))
            
            time.sleep(UPDATE_INTERVAL)
            
        except Exception as e:
            print(f"Error: {e}")
            time.sleep(1)

if __name__ == "__main__":
    main()
