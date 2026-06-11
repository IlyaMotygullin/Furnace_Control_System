#include <WiFi.h>
#include <LittleFS.h>
#include <Adafruit_MAX31856.h>
#include "time.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>

// -> logger_system
  /**
    в данном блоке будет реализовываться системы считывания данных с весов и термопары,
    а также будет реализована запись получаемых данных в файловую систему, excel, google-sheets
  */

  /**
    для того чтобы считывать данные с весов воспользуемся интервальным чтением,
    при помощи таймеров, в следствие чего пометим переменные weight и temperature
    модификатором volatile, а также создам две переменные типа hw_timer_t и создадим
    переменные типа bool flag_read_weight и flag_read_temperature с модификатором volatile.
  */

  volatile float weight = 0;
  hw_timer_t* weight_timer_read = NULL;
  volatile bool flag_read_weight = false;

  volatile float temperature = 0;
  hw_timer_t* temperature_timer_read = NULL;
  volatile bool flag_read_temperature = false;

  /**
    для того чтобы считывать данные с весов нужна плата преобразователь RS232-TTL,
    а также для того чтобы принимать входящие данные реализуем дополнительную функцию,
    которая будет настраивать последовательный порт Serial1, используя пины GPIO16 - RX,
    GPIO17 - TX
  */

  #define RX_PIN 16
  #define TX_PIN 17

  void IRAM_ATTR change_flag_weight() {
    flag_read_weight = true;
  }

  void timer_weight_initialize_function() {
    weight_timer_read = timerBegin(1000000);
    timerAttachInterrupt(weight_timer_read, &change_flag_weight);
    timerAlarm(weight_timer_read, 2000000, true, 0);
    timerStart(weight_timer_read);
  }

  void IRAM_ATTR change_flag_temperature() {
    flag_read_temperature = true;
  }

  void timer_temperature_initialize_function() {
    temperature_timer_read = timerBegin(1000000);
    timerAttachInterrupt(temperature_timer_read, &change_flag_temperature);
    timerAlarm(temperature_timer_read, 2000000, true, 0);
    timerStart(temperature_timer_read);
  }

  void setup_serial_port_function() {
    Serial1.begin(9600, SERIAL_8N1, RX_PIN, TX_PIN);
  }

  void read_weight_function() {
    if (Serial1.available() > 0) {
      if (flag_read_weight) {
        flag_read_weight = false;
        String data = Serial1.readStringUntil('\n');
        if (data.length() > 0) {
          weight = data.toFloat();
          Serial.print("Weight: ");
          Serial.println(weight);
        }
      }
    }
  } 

  /**
    Для того чтобы считывать данные термопары необходимо к Esp32
    подключить плату MAX31856, а также в прошивке создать объект
    Adafruit_MAX31856 termocouple() для того чтобы настроить драйвер
    этой платы указав пины для протокола SPI по которому будет происходить
    передача данных
  */
  #define MAX_SCK_PIN 18
  #define MAX_SDO_PIN 19
  #define MAX_SDI_PIN 23
  #define MAX_CS_PIN 5

  Adafruit_MAX31856 termocouple = 
    Adafruit_MAX31856(MAX_CS_PIN, MAX_SDI_PIN, MAX_SDO_PIN, MAX_SCK_PIN);

  void read_temperature_function() {
    if (flag_read_temperature) {
      flag_read_temperature = false;
      temperature = termocouple.readThermocoupleTemperature();
      Serial.print("Temperature: ");
      Serial.println(temperature);
    }
  }

  // -> file_system
    /**
      данный блок вход в состав блока логирования. 
      В данном блоке будет реализована запись данных в файловую систему esp32.
    */

    void initial_file_system_function() {
      while (!LittleFS.begin()) {
        delay(1000);
        Serial.println("Идет инициализация файловой системы");
      }
    }

    /**
      Основной метод для записи данных в файловую систему.
    */
    void write_file_function(fs::FS &fs, const char* path, const char* data) {
      File file = fs.open(path, FILE_WRITE);
      if (!file) {
        Serial.println("Не удалось открыть файл для записи.");
        return;
      }
      if (file.print(data)) {
        Serial.println("Файл записан");
      }
      file.close();
    }
  // -> file_system

  // -> data_straemer excel
    /**
      Для того чтобы логировать данные в excel необходимо воспользоваться Serial port.
      Так как в Serial port я вывожу информацию не только получаемых данных, но и системные логи.
      Для решения данной проблемы создадим еще один Serial port, который будет отвечать за передачу
      данных в excel-таблицы.
    */
    #define RX_PIN_EXCEL 33
    #define TX_PIN_EXCEL 32

    void initial_serial_port_excel_function() {
      Serial2.begin(9600, SERIAL_8N1, RX_PIN_EXCEL, TX_PIN_EXCEL);
    }

    void print_excel_function() {
      Serial2.print(weight);
      Serial2.print(",");
      Serial2.println(temperature);
    }
  // -> data_streamer excel

  // -> google-sheets
    /**
      Для того чтобы передавать данные в google-sheets необходимо выполнить два условия:
      1) подключение к сети wifi, в противном случае передача данных не осуществиться;
      2) Google Scripts Apps на стороне пользователя.
      Esp32 может быть как точкой доступа, так и подключаться к сети wifi, а также одновременно
      При помощи сервера нужно скидывать готовый Google Scripts для того чтобы пользователь 
      мог передавать даныне
    */

    /**
      Данная функция подключает esp32 к сети wifi, однако имя сети и пароль, пользователь
      задает при помощи сервера или же при помощи взаимодействия с дисплеем в режиме настроек.
    */
    bool connect_wifi_function(String name_wifi, String password_wifi) {
      WiFi.begin(name_wifi, password_wifi);
      int attemps = 0;

      while (WiFi.status() != WL_CONNECTED && attemps < 40) {
        delay(200);
        attemps++;
        Serial.println("Идет подключение к wifi");
      }

      if (WiFi.status() == WL_CONNECTED) {
        Serial.println("Удалось подключиться к сети wifi.");
        Serial.println(WiFi.localIP());
        return true;
      }
      Serial.println("Не удалось подключиться к сети wifi.");
      return false;
    }

    /**
      создадим google-script, который сервер будет отправлять пользователю 
      в google-scripts.
    */
    const char google_script[] PROGMEM = R"rawliteral(
      const CONFIG = {
        SHEET_NAME: "Sheet1",
  
        // Секретный ключ для защиты от несанкционированной отправки
        // ⚠️ Обязательно измените на свой уникальный ключ!
        SECRET_KEY: "your_secret_key_here",
  
        // Имена столбцов (порядок важен!)
        COLUMNS: {
          TIMESTAMP: "timestamp",
          WEIGHT: "weight", 
          TEMPERATURE: "temperature",
          INFO: "info"
        }
      };

      function doPost(request) {
        try {
          if (!request || !request.postData || !request.postData.contents) {
          return createResponse("error", "Нет данных", "Empty request");
        }
    
        let data;
        try {
          data = JSON.parse(request.postData.contents);
        } catch (e) {
          return createResponse("error", "Ошибка парсинга JSON", e.toString());
        }

        if (data.key !== CONFIG.SECRET_KEY) {
          return createResponse("error", "Неверный ключ доступа", "Invalid key");
        }
    
        const sheet = SpreadsheetApp.getActiveSpreadsheet().getSheetByName(CONFIG.SHEET_NAME);
        if (!sheet) {
          return createResponse("error", "Лист не найден", `Sheet '${CONFIG.SHEET_NAME}' not found`);
        }
    
        if (sheet.getLastRow() === 0) {
          sheet.appendRow([
            CONFIG.COLUMNS.TIMESTAMP,
            CONFIG.COLUMNS.WEIGHT,
            CONFIG.COLUMNS.TEMPERATURE,
            CONFIG.COLUMNS.INFO
          ]);
        }

        const timestamp = new Date(); // текущее время сервера
        const weight = data.weight !== undefined ? data.weight : "";
        const temperature = data.temperature !== undefined ? data.temperature : "";
        const info = data.info !== undefined ? data.info : "";
        sheet.appendRow([timestamp, weight, temperature, info]);
    
        return createResponse("ok", "Данные сохранены", {
          row: sheet.getLastRow(),
          timestamp: timestamp,
          weight: weight,
          temperature: temperature
        });
    
        } catch (error) {
          return createResponse("error", "Внутренняя ошибка сервера", error.toString());
        }
      }

      function doGet() {
        return ContentService
        .createTextOutput(JSON.stringify({
          status: "ok",
          message: "Google Sheets API для ESP32 работает",
          timestamp: new Date().toISOString(),
          instructions: "Используйте POST запрос с JSON: {\"key\":\"your_key\",\"weight\":123.45,\"temperature\":24.5,\"info\":\"text\"}"
        }))
        .setMimeType(ContentService.MimeType.JSON);
      }

      function createResponse(status, message, data) {
        const response = {
          result: status,
          message: message,
          data: data
      };
  
      return ContentService
        .createTextOutput(JSON.stringify(response))
        .setMimeType(ContentService.MimeType.JSON);
      }

      function createNewSheet(sheetName) {
        const ss = SpreadsheetApp.getActiveSpreadsheet();
        let sheet = ss.getSheetByName(sheetName);
  
        if (!sheet) {
          sheet = ss.insertSheet(sheetName);
          sheet.appendRow(["timestamp", "weight", "temperature", "info"]);
          return `Лист "${sheetName}" создан`;
        }
        return `Лист "${sheetName}" уже существует`;
      }

      function clearOldData(daysToKeep = 30) {
        const sheet = SpreadsheetApp.getActiveSpreadsheet().getSheetByName(CONFIG.SHEET_NAME);
        if (!sheet) return;
  
        const lastRow = sheet.getLastRow();
        if (lastRow <= 1) return;
  
        const data = sheet.getRange("A:A").getValues();
        const cutoffDate = new Date();
        cutoffDate.setDate(cutoffDate.getDate() - daysToKeep);
  
        let rowsToDelete = [];
        for (let i = lastRow - 1; i >= 1; i--) {
          if (data[i][0] instanceof Date && data[i][0] < cutoffDate) {
            rowsToDelete.push(i + 1);
          }
        }
        rowsToDelete.forEach(row => sheet.deleteRow(row));
      }
    )rawliteral";

    bool post_to_google_function(bool flag_connect_wifi, float weight, float temperature, String url_google_sheets, String secret_key, const char* info = "") {
      if (!flag_connect_wifi) {
        Serial.println("Нет подключения к wifi.");
        return false;
      }
      if (url_google_sheets.isEmpty()) {
        Serial.println("Url не задан.");
        return false;
      }
      HTTPClient http;
      http.begin(url_google_sheets);
      http.setFollowRedirect(HTTPC_STRICT_FOLLOW_REDIRECTS);
      http.addHeader("Content-Type", "application/json");

      DynamicJsonDocument document(512);
      document["key"] = secret_key;
      document["weight"] = weight;
      document["temperature"] = temperature;
      document["info"] = info;

      String payload;
      serializeJson(document, payload);

      int http_response_code = http.POST(payload);
      if (http_response_code > 0) {
        String response = http.getString();
        http.end();
        return response.indexOf("\"result\":\"ok\"") != -1;
      } else {
        http.end();
        return false;
      }
    }
  // -> google-sheets
// -> logger_system

// -> server_system
// -> server_system

void setup() {
  Serial.begin(115200);
  setup_serial_port_function();
  initial_serial_port_excel_function();
  initial_file_system_function();

  if (!termocouple.begin()) {
    Serial.println("ОШИБКА: MAX31856 не найден!");
    while (1) {
      delay(1000);
    }
  }
  termocouple.setThermocoupleType(MAX31856_TCTYPE_K);

  // -> запуск таймеров
  /**
    в дальнейшем пользователь будет иметь возможность устанавливать временные интервалы,
    при помощи веб-интерфейса, lvgl-интерфейса.
  */
  timer_weight_initialize_function();
  timer_temperature_initialize_function();
}

void loop() {
  read_weight_function();
  read_temperature_function();
  delay(100);
}
