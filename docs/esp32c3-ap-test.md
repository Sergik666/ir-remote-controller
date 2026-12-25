# ESP32-C3 independent AP test
Select esp32c3_ap_test in PlatformIO: same stable Espressif32 6.12.0 /
Arduino 2.0.17, COM8. This test compiles only the AP test source. No station
connection, IR, filesystem, MQTT, OTA or internet sharing.

After upload, open Serial Monitor. The temporary WPA2 password and AP IP are
printed every 5 seconds. Turn off the phone hotspot; connect the phone to
IR-C3-test and enter the temporary password as shown. If Android asks about
no internet, keep the Wi-Fi connection. Open http://192.168.4.1/ or the
actual IP shown in the log. A successful request shows ESP32-C3 AP OK and
prints C3 AP HTTP request received. The client count should be 1. The
temporary password is regenerated at each reset and unrelated to home Wi-Fi.
No need to share that password in the log. Disconnect the phone once done.
