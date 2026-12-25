#include <Wire.h>
#include <RTClib.h>
#include <BH1750.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_AHTX0.h>
#include <Adafruit_BMP280.h>
#include <WiFi.h>
#include <ThingSpeak.h>
#include "esp_timer.h"
#include <math.h>
#include "secrets.h"  // copiar secrets.example.h como secrets.h

// —— Wi-Fi y ThingSpeak ——
const char* ssid        = WIFI_SSID;
const char* password    = WIFI_PASSWORD;
const char* writeAPIKey = THINGSPEAK_WRITE_KEY;
unsigned long channelID = THINGSPEAK_CHANNEL_ID;

// —— Pines ——
#define SDA_PIN    21
#define SCL_PIN    22
#define PIN_MAX    34
#define PIN_MQ7    32
#define PIN_MQ135  35

// —— Objetos sensores ——
WiFiClient     client;
RTC_DS3231     rtc;
BH1750 lightSensor(0x23);
Adafruit_AHTX0 aht;
Adafruit_BMP280 bmp;

// —— Variables ISR ——
volatile bool flag1s = false;
volatile bool flag15s = false;

hw_timer_t* timer1s = NULL;
hw_timer_t* timer15s = NULL;

// —— Acumuladores y contador ——
float sumTemp = 0, sumHum = 0, sumPres = 0, sumLuz = 0;
float sumCO = 0, sumCO2 = 0, sumSon = 0;
int muestras = 0;

// —— Funciones de sensores analógicos ——
float leerCO(int pin) {
  int adc = analogRead(pin);
  float voltaje = adc * (3.3 / 4095.0);
  float ppm = pow(10, ((-voltaje + 2.5) / 0.35));
  return ppm;
}

float leerCO2(int pin) {
  int adc = analogRead(pin);
  float voltaje = adc * (3.3 / 4095.0);
  if (voltaje < 0.1) return NAN;  // evitar división por cero o resultados falsos
  float ppm = 116.6020682 * pow((voltaje / 3.3), -2.769034857);
  return ppm;
}

float leerSonido(int pin) {
  const int N = 500;
  float suma = 0;
  for (int i = 0; i < N; i++) {
    int val = analogRead(pin);
    float voltaje = val * (3.3 / 4095.0);
    float offset = voltaje - 1.65;
    suma += offset * offset;
  }
  float rms = sqrt(suma / N);
  if (rms < 0.006) return 0;  // Evita división por cero o log de valores muy pequeños
  float db = 20 * log10(rms / 0.006);
  return db;
}

// —— ISR cada 1 segundo ——
void IRAM_ATTR onTimer1s() {
  flag1s = true;
}

// —— ISR cada 15 segundos ——
void IRAM_ATTR onTimer15s() {
  flag15s = true;
}

void setup() {
  Serial.begin(115200);
  Wire.begin(SDA_PIN, SCL_PIN);
  Serial.println("Iniciando Sistema");


  if (!rtc.begin()) { Serial.println("! Error RTC"); while (1); }

  // — Sincronizar una vez desde la compilación —
  // rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));  // Solo si no está sincronizado

  if (!lightSensor.begin(BH1750::CONTINUOUS_HIGH_RES_MODE)) { Serial.println("! Error BH1750"); while (1); }
  if (!aht.begin()) { Serial.println("! Error AHT20"); while (1); }
  if (!bmp.begin(0x77)) { Serial.println("! Error BMP280"); while (1); }

  WiFi.begin(ssid, password);
  Serial.print("Conectando WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(300); Serial.print(".");
  }
  Serial.println(" ✓");
  ThingSpeak.begin(client);

  // —— Timer cada 1s ——
  timer1s = timerBegin(0, 80, true);  // 80 MHz / 80 = 1 MHz
  timerAttachInterrupt(timer1s, &onTimer1s, true);
  timerAlarmWrite(timer1s, 1000000, true); // 1s
  timerAlarmEnable(timer1s);

  // —— Timer cada 15s ——
  timer15s = timerBegin(1, 80, true);
  timerAttachInterrupt(timer15s, &onTimer15s, true);
  timerAlarmWrite(timer15s, 16000000, true); // 15s
  timerAlarmEnable(timer15s);
}

void loop() {
  // — Reconexión Wi-Fi si se pierde —
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi perdido. Reconectando...");
    WiFi.disconnect();
    WiFi.begin(ssid, password);
    delay(1000);
    return;  // Esperar reconexión antes de seguir
  }

  if (flag1s) {
    flag1s = false;

    // Leer sensores
    float lux  = lightSensor.readLightLevel();
    sensors_event_t humEv, tempEv;
    aht.getEvent(&humEv, &tempEv);
    float temp = tempEv.temperature;
    float hum  = humEv.relative_humidity;
    float pres = bmp.readPressure() / 100.0F;
    float co   = leerCO(PIN_MQ7);
    float co2  = leerCO2(PIN_MQ135);
    float son  = leerSonido(PIN_MAX);

    // Mostrar en tiempo real
    Serial.printf("[Muestra %d] T:%.2f H:%.2f P:%.2f L:%.1f CO:%.1f CO2:%.1f dB:%.1f\n",
                  muestras + 1, temp, hum, pres, lux, co, co2, son);

    // Acumular (solo si son válidos)
    if (!isnan(temp)) sumTemp += temp;
    if (!isnan(hum))  sumHum  += hum;
    if (!isnan(pres)) sumPres += pres;
    if (!isnan(lux))  sumLuz  += lux;
    if (!isnan(co))   sumCO   += co;
    if (!isnan(co2))  sumCO2  += co2;
    if (!isnan(son))  sumSon  += son;
    muestras++;
  }

  if (flag15s) {
    flag15s = false;

    if (muestras == 0) return;

    float avgTemp = sumTemp / muestras;
    float avgHum  = sumHum / muestras;
    float avgPres = sumPres / muestras;
    float avgLuz  = sumLuz / muestras;
    float avgCO   = sumCO / muestras;
    float avgCO2  = sumCO2 / muestras;
    float avgSon  = sumSon / muestras;
    DateTime now  = rtc.now();

    ThingSpeak.setField(1, avgTemp);
    ThingSpeak.setField(2, avgHum);
    ThingSpeak.setField(3, avgPres);
    ThingSpeak.setField(4, avgLuz);
    ThingSpeak.setField(5, avgCO);
    ThingSpeak.setField(6, avgCO2);
    ThingSpeak.setField(7, avgSon);
    ThingSpeak.setField(8, String(now.timestamp()).c_str());

    int resp = ThingSpeak.writeFields(channelID, writeAPIKey);
    if (resp == 200) Serial.println("✓ Enviado a ThingSpeak");
    else Serial.printf("! Error TS: %d\n", resp);

    // Reset valores
    sumTemp = sumHum = sumPres = sumLuz = 0;
    sumCO = sumCO2 = sumSon = 0;
    muestras = 0;
  }
}
