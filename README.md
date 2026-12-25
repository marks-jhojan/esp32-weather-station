# Estación meteorológica con ESP32

Lee los sensores cada segundo y usa un temporizador de 16 segundos para los envíos a ThingSpeak.

- **Sensores:** AHT20, BMP280, BH1750, reloj DS3231, MQ-7, MQ-135 y micrófono analógico.
- **Configuración:** copia `weather_station/secrets.example.h` como `secrets.h` y escribe tu red, la clave de ThingSpeak y el canal. `secrets.h` no se sube.
- **Límites:** CO, CO2 y sonido se calculan con fórmulas sin calibración documentada. El código usa la API de temporizadores anterior a la versión 3 del núcleo ESP32 para Arduino. En esta copia no se volvió a compilar.

## English summary

ESP32 weather station: temperature, humidity, pressure, light, gas and sound, sampled every second and sent to ThingSpeak. Copy `secrets.example.h` to `secrets.h` first. Gas and sound values have no documented calibration.
