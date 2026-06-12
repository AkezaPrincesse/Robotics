"""
Standalone MQTT servo test.
Run this BEFORE the full system to confirm each layer works.

Usage:
    python addons/mqtt_servo_tracking/test_mqtt_servo.py

It will:
  1. Connect to the broker and report success/failure.
  2. Send LEFT, RIGHT, CENTER, SEARCH, IDLE one by one with a 2s pause.
  3. Also subscribe to the same topic so you can see your own messages arrive.

Watch the ESP8266 Serial Monitor at 115200 baud in parallel.
You should see "[MQTT] Received: LEFT" etc. appear there.
"""
import time
import sys

try:
    import paho.mqtt.client as mqtt
except ImportError:
    print("ERROR: paho-mqtt not installed. Run: pip install paho-mqtt")
    sys.exit(1)

BROKER   = "157.173.101.159"
PORT     = 1883
TOPIC    = "vision/teamalpha/servo"  # private topic — no other team publishes here
SEQUENCE = ["LEFT", "RIGHT", "CENTER", "SEARCH", "LEFT", "RIGHT", "CENTER", "IDLE"]
PAUSE    = 2.0  # seconds between commands

connected = False

def on_connect(client, userdata, flags, rc, properties=None):
    global connected
    if rc == 0:
        connected = True
        print(f"[OK]  Connected to broker {BROKER}:{PORT}")
        client.subscribe(TOPIC)
        print(f"[OK]  Subscribed to {TOPIC}  (you will see your own messages echoed back)")
    else:
        print(f"[ERR] Connection refused — code {rc}")
        codes = {
            1: "Incorrect protocol version",
            2: "Invalid client identifier",
            3: "Broker unavailable",
            4: "Bad username or password",
            5: "Not authorised",
        }
        print(f"      Reason: {codes.get(rc, 'Unknown')}")

def on_disconnect(client, userdata, *args):
    global connected
    connected = False
    print("[WARN] Disconnected from broker")

def on_message(client, userdata, msg):
    print(f"[ECHO] Broker delivered: {msg.payload.decode()}")

def main():
    client = mqtt.Client(client_id="servo-test", clean_session=True, protocol=mqtt.MQTTv311)
    client.on_connect    = on_connect
    client.on_disconnect = on_disconnect
    client.on_message    = on_message

    print(f"\nConnecting to {BROKER}:{PORT} ...")
    try:
        client.connect(BROKER, PORT, keepalive=10)
    except Exception as e:
        print(f"[ERR] Cannot reach broker: {e}")
        print("      Check that the broker IP is correct and you are on the same network.")
        sys.exit(1)

    client.loop_start()
    time.sleep(2)

    if not connected:
        print("[ERR] Did not connect within 2s. Broker may be down or unreachable.")
        client.loop_stop()
        sys.exit(1)

    print(f"\nSending commands to topic '{TOPIC}' — watch ESP8266 Serial Monitor\n")
    for cmd in SEQUENCE:
        print(f"[SEND] {cmd}")
        client.publish(TOPIC, payload=cmd, qos=1)
        time.sleep(PAUSE)

    print("\nTest complete.")
    print("If the ESP8266 Serial Monitor showed each command but the servo did NOT move:")
    print("  -> Check servo wiring: signal to D5, 5V power, shared GND with ESP8266")
    print("If the Serial Monitor showed nothing:")
    print("  -> ESP8266 is not connected to MQTT broker (check Wi-Fi credentials in firmware)")
    print("If this script failed to connect:")
    print("  -> PC cannot reach the broker (check network / broker IP)")

    client.loop_stop()
    client.disconnect()

if __name__ == "__main__":
    main()
