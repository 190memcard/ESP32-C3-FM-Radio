# Фото прототипу / Prototype photo gallery

[Українська документація](../README.md) · [English documentation](../README.en.md)

Оригінальні фотографії автора. Фото компонентів і прототипу можуть відрізнятися від кінцевої розводки.  
Original photographs supplied by the author. Component and prototype photographs may differ from the final wiring.

## Робочий OLED / Working OLED

<p align="center">
 <img src="photos/prototype-oled.webp" width="380" alt="Working OLED showing the station PEREC FM">
</p>

Наявні RDS PS, частота, RSSI, стан акумулятора, гучність та номер пресета.  
RDS PS, frequency, RSSI, battery state, volume and preset number displayed on the prototype.

## ESP32-C3 & SSD1306

<p align="center">
  <img src="photos/esp32-c3-front.webp" width="220" alt="ESP32-C3 front">
  <img src="photos/esp32-c3-back.webp" width="220" alt="ESP32-C3 back">
  <img src="photos/ssd1306.webp" width="220" alt="External SSD1306 OLED">
</p>

Плата ESP32-C3 має вбудований малий дисплей; скетч використовує зовнішній SSD1306.  
The ESP32-C3 board has a small built-in display; the sketch uses the external SSD1306.

## RDA5807M (RRD-102 Ver:2.0)

<p align="center">
  <img src="photos/rda5807m-front.webp" width="250" alt="RDA5807M component side">
  <img src="photos/rrd102-back.webp" width="250" alt="RRD-102 marked reverse side">
</p>

Фото з двох сторін. Перевірте орієнтацію та розпіновку конкретної ревізії перед паянням.  
Both sides of the module. Verify orientation and the pinout for your revision before soldering.

## FOXEER KEY23_V1_1 & PAM8403

<p align="center">
  <img src="photos/foxeer-front.webp" width="220" alt="Five buttons on FOXEER keypad">
  <img src="photos/foxeer-back.webp" width="220" alt="FOXEER keypad reverse">
  <img src="photos/pam8403.webp" width="220" alt="PAM8403 amplifier">
</p>

П'ятикнопкова резистивна клавіатура та двоканальний підсилювач; використовується один канал.  
Five-button resistive keypad and stereo amplifier; only one output channel is used.

## INA226

<p align="center">
  <img src="photos/ina226-front-stock.webp" width="250" alt="INA226 with its stock R100 shunt">
  <img src="photos/ina226-back.webp" width="250" alt="Reverse side and contact markings">
</p>

**До модифікації:** штатний R100 видно на фото. Для вимірювання через R005 павербанка в прототипі його випаяно.  
**Before modification:** the factory R100 is visible. It was removed in the prototype to sense the powerbank's R005 shunt.

## SW6206 / V1284

<p align="center">
  <img src="photos/sw6206-front.webp" width="250" alt="Powerbank board front">
  <img src="photos/sw6206-back.webp" width="250" alt="Powerbank board rear">
</p>

Плата 1S-павербанка. Фото не є картою паяння: перевіряйте контакти та схему конкретної плати.  
1S powerbank PCB. These photos are not a solder pad map; verify the exact board and connections.

## Ілюстрації / Diagrams

- [Модулі / Wiring](diagrams/wiring.svg)
- [Кнопки та звук / Keypad and audio](diagrams/keypad-audio.svg)
- [Живлення та INA226 / Power and INA226](diagrams/power-ina226.svg)
- [Інтерфейс OLED / OLED interface](diagrams/display.svg)

Ілюстрації — пояснювальні схеми, не фотографії готового виробу.  
The diagrams are explanatory illustrations, not photographs of a finished product.
