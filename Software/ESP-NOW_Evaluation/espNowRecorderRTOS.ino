#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>

#include <Wire.h>
#include <SPI.h>
#include <Arduino.h>

#include "FS.h"
#include "SD.h"
#include "SPI.h"

//Deferentiate between a real device and a prototype version 
#define real true

//Override to simulate other nodes/ modes 
#define overrideID -1
#define overrideMaster -1

//Real Device
#if real
  #define DeviceTypeSelector 1
  #define MasterSelect 0
  #define SlaveSelect0 4
  #define SlaveSelect1 6
  #define SlaveSelect2 10
  #define SlaveSelect3 5

  #define ledGreen 3
  #define ledOrange 4
  #define ledRed 5

  #define sck 6
  #define miso 2
  #define mosi 7
  #define cs  10
#else
//testing
  #define DeviceTypeSelector 27
  #define MasterSelect 26
  #define SlaveSelect0 25
  #define SlaveSelect1 33
  #define SlaveSelect2 32
  #define SlaveSelect3 35

  #define ledGreen 3
  #define ledOrange 3
  #define ledRed 3
  #define sck 18
  #define miso 19
  #define mosi 23
  #define cs  5
#endif

#define SerialOutput true
#define SD_CardOutput false

#define NoDevices 6
#define agregate 1
#define delayTime 10

uint8_t broadcastAddress[] = {0x32,0xFA,0xFA,0x3F,0x2C,0xFA};
esp_now_peer_info_t peerInfo;

bool slaves[20] = {};

bool startWriting = false;

uint8_t ownID = 0;
File file;
void writeStringToFile(String toWrite){
    #if SerialOutput
      Serial.println(toWrite);
    #endif
    #if SD_CardOutput
      file.println(toWrite.c_str());
    #endif
}
bool last = true;


String localWrite;

int count = 0;

void taskCollector(void *pvParameters)
{
  TickType_t lastWakeTime = xTaskGetTickCount();

  const TickType_t period = pdMS_TO_TICKS(delayTime);
  while (true)
  { 
    if(startWriting){
      localWrite = String(NoDevices)+","+String(millis())+","+count;
      count++;
      writeStringToFile(localWrite);
      #if SD_CardOutput && NoDevices == 0
          file.flush();
      #endif
    }
    vTaskDelayUntil(&lastWakeTime, period);
  }
}

void taskSender(void *pvParameters)
{

  TickType_t lastWakeTime = xTaskGetTickCount();

  const TickType_t period = pdMS_TO_TICKS(delayTime);

  while (true)
  { 
    sendData();
    vTaskDelayUntil(&lastWakeTime, period);
  }
}




void OnDataRecv(const uint8_t * mac_addr, const uint8_t *incomingData, int len) {
  // Update the structures with the new incoming data
  if(startWriting){
    //first byte is id
    unsigned char id = static_cast<unsigned char>(incomingData[0]);

    int dataEntryRead = 0;
    int nextDataStart = 1;


    while(dataEntryRead < agregate){
      //readout time and send id
      String writeOut = "";
      unsigned long time = 0;
      time = incomingData[nextDataStart+3];
      time = time << 8;
      time = time | incomingData[nextDataStart+2];
      time = time << 8;
      time = time | incomingData[nextDataStart+1];
      time = time << 8;
      time = time | incomingData[nextDataStart+0];

      unsigned long number = 0;
      number = incomingData[nextDataStart+7];
      number = number << 8;
      number = number | incomingData[nextDataStart+6];
      number = number << 8;
      number = number | incomingData[nextDataStart+5];
      number = number << 8;
      number = number | incomingData[nextDataStart+4];

      nextDataStart += 8;
      dataEntryRead += 1;

      //concatinate time and number
      writeOut+=String(id)+"," +String(time) +","+String(number);
      writeStringToFile(writeOut);
    }

    #if SD_CardOutput
      file.flush();
    #endif

  }
  else{
    uint8_t senderID = incomingData[0];
    slaves[senderID] = 1;
    int totalDevices = 0;
    for(int i = 0; i< 20; i++){
      if(slaves[i]){
        totalDevices +=1;
      }
    }

    if(totalDevices == NoDevices){
      digitalWrite( ledGreen , 1);
      startWriting = true;
      Serial.println("Got all Devices Switching to writemode");
      xTaskCreate(taskCollector, "Task2", 2048, NULL, 1, NULL);
    }
  }
}


bool mode = true;

void setup() {

  Serial.begin(500000);
  pinMode(DeviceTypeSelector, INPUT_PULLUP);
  mode = digitalRead(DeviceTypeSelector);
  #if overrideMaster > -1
    mode = false;
  #endif
  #if overrideMaster > 0
    mode = true;
  #endif
  if(mode == true){
    //finger-Node
    
    //read ID
    pinMode(SlaveSelect0, INPUT_PULLUP);
    pinMode(SlaveSelect1, INPUT_PULLUP);
    pinMode(SlaveSelect2, INPUT_PULLUP);
    pinMode(SlaveSelect3, INPUT_PULLUP);
    ownID = (digitalRead(SlaveSelect0)<<3) | (digitalRead(SlaveSelect1)<<2) | (digitalRead(SlaveSelect2)<<1) | (digitalRead(SlaveSelect3));
    
    if(agregate >= 5)
      delay(ownID*10);    
    if(agregate == 3 || agregate == 4)
      delay(ownID*5);
    if(agregate == 2)
      delay(ownID*3);
    if(agregate == 1)
      delay(ownID);
    
    #if overrideID > -1
    ownID = overrideID;
    #endif
    delay(1000);
    // Set device as a Wi-Fi Station
    WiFi.mode(WIFI_STA);
    WiFi.setChannel(6);
    esp_wifi_set_ps(WIFI_PS_NONE);

    // Init ESP-NOW
    if (esp_now_init() != ESP_OK) {
      Serial.println("Error initializing ESP-NOW");
      return;
    }
    
    // Register peer
    memcpy(peerInfo.peer_addr, broadcastAddress, 6);
    peerInfo.channel = 6;  
    peerInfo.encrypt = false;
    
    // Add peer        
    if (esp_now_add_peer(&peerInfo) != ESP_OK){
      Serial.println("Failed to add peer");
      return;
    }
    
    //create task
    xTaskCreate(taskSender, "CollectAndSend_Task", 2048, NULL, 1, NULL);
    
  }
  else{
    //collector
    
    //setup LEDs
    pinMode( ledGreen , OUTPUT);
    pinMode( ledOrange , OUTPUT);
    pinMode( ledRed , OUTPUT);
    digitalWrite( ledRed , 1);

    // Set device as a Wi-Fi Station
    WiFi.mode(WIFI_STA);
    WiFi.setChannel(6);
    esp_wifi_set_ps(WIFI_PS_NONE);
    esp_wifi_set_mac(WIFI_IF_STA, &broadcastAddress[0]);
    delay(4000);
    
    //init ESP-NOW
    if (esp_now_init() != ESP_OK) {
      digitalWrite( ledOrange , 1);
      Serial.println("Error initializing ESP-NOW");
      return;
    }
    
    //Mount Sd-Card
    #if SD_CardOutput
      SPI.begin(sck, miso, mosi, cs);
      if (!SD.begin(cs)){
          digitalWrite( ledOrange , 1);
          Serial.println("Card Mount Failed");

      }

      String filename = "/fingerData.csv";
      file = SD.open(filename.c_str(),FILE_WRITE);
      if(!file){
          digitalWrite( ledOrange , 1);
          Serial.println("Failed to open file\n");
      }
      file.println("node,time,id");
      file.flush();
    #endif

    //set all nodes to 0
    for(int i = 0; i < NoDevices+1; i++){
      slaves[i] = 0;
    }
    
    //if alone
    if(NoDevices == 0){
      digitalWrite( ledGreen , 1);
      startWriting = true;
      xTaskCreate(taskCollector, "LocalCollect_Task", 2048, NULL, 1, NULL);
    }
    //register callback
    esp_now_register_recv_cb(esp_now_recv_cb_t(OnDataRecv));
  }
}



uint8_t dataSend[1 +(8*agregate)+1];

long id = 0;

int t = sizeof(id);

int dataInArray = 0;
int nextData = 1;

void sendData() {
  if(dataInArray == 0){
    dataSend[0] = ownID;
  }
  unsigned long currentTime = millis();

  dataSend[nextData] = currentTime & 255;
  currentTime = currentTime >> 8;
  dataSend[nextData+1] = currentTime & 255;
  currentTime = currentTime >> 8;
  dataSend[nextData+2] = currentTime & 255;
  currentTime = currentTime >> 8;
  dataSend[nextData+3] = currentTime & 255;
  currentTime = currentTime >> 8;

  unsigned long idToWrite = id;
  dataSend[nextData+4] = idToWrite & 255;
  idToWrite = idToWrite >> 8;
  dataSend[nextData+5] = idToWrite & 255;
  idToWrite = idToWrite >> 8;
  dataSend[nextData+6] = idToWrite & 255;
  idToWrite = idToWrite >> 8;
  dataSend[nextData+7] = idToWrite & 255;
  dataInArray += 1;
  nextData += 8;
  id += 1;

  if(dataInArray == agregate){
    dataInArray = 0;
    nextData = 1;
    esp_err_t result = esp_now_send(broadcastAddress, (uint8_t *) &dataSend, sizeof(dataSend));
  }
}

void loop() {
}
