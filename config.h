// config.h — Cấu hình thiết bị. ĐỔI các giá trị <...> trước khi chạy.
// LƯU Ý: nếu chia sẻ project Wokwi ở chế độ public thì file này cũng public.
// Hãy dùng tài khoản MQTT riêng cho thiết bị, chỉ cấp quyền trên door/<DEVICE_ID>/#
#pragma once

// ---------- Wi-Fi (Wokwi) ----------
#define WIFI_SSID      "Wokwi-GUEST"
#define WIFI_PASS      ""
#define WIFI_CHANNEL   6            // Wokwi kết nối nhanh hơn khi chỉ định kênh 6

// ---------- MQTT over TLS (HiveMQ Cloud, gói Serverless miễn phí) ----------
#define MQTT_HOST      "fd1b40adf3a24e02bb793de983f6a6ad.s1.eu.hivemq.cloud"
#define MQTT_PORT      8883
#define MQTT_USER      "door01-dev"
#define MQTT_PASS      "door01-dev@123"
#define DEVICE_ID      "door01"     // topic gốc: door/door01/...
#define MQTT_INSECURE  0            // 1 = bỏ kiểm tra chứng chỉ (CHỈ để gỡ lỗi)

// ---------- Thời gian ----------
#define TZ_INFO        "<+07>-7"    // Việt Nam UTC+7
#define NTP_1          "pool.ntp.org"
#define NTP_2          "time.google.com"

// ---------- Chế độ ban đêm (AUTO) ----------
#define NIGHT_START_H  22
#define NIGHT_END_H    6
#define DISARM_MINUTES 30           // nhập PIN đúng → tạm ngắt báo động 30 phút

// ---------- PIN: chỉ lưu SHA-256(salt + PIN), không lưu PIN gốc ----------
// PIN mặc định = 2468. Đổi PIN: python3 -c "import hashlib;print(hashlib.sha256(b'door01-salt-v1'+b'NEWPIN').hexdigest())"
#define PIN_SALT       "door01-salt-v1"
#define PIN_SHA256_HEX "03d761f7c06bdc7f8f8c460426f5e3a89324195d5f07ed89f1936114563350bc"
#define PIN_MAX_FAIL   3
#define PIN_LOCK_S     60

// ---------- Phát hiện bất thường ----------
#define Z_THRESHOLD    3.0f
#define CMD_MAX_SKEW_S 120          // lệnh MQTT có ts lệch quá 120 s → từ chối (chống phát lại)

// ---------- Cảm biến ----------
#define DIST_ON_CM     50           // < 50 cm → có người
#define DIST_OFF_CM    60           // > 60 cm → hết người (trễ/hysteresis)
#define DEBOUNCE_N     3            // 3 tick × 25 ms

// Chứng chỉ gốc ISRG Root X1 (Let's Encrypt) — HiveMQ Cloud dùng chuỗi chứng chỉ này
static const char ROOT_CA[] PROGMEM = R"PEM(
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
)PEM";
