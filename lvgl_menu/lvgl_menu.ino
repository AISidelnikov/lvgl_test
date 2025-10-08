#include "Arduino.h"
#include <SPI.h>
#include "pin_config.h"
#include "picoImage.h"
#include "TFT_eSPI.h"
#include "lvgl.h"
#include "MBED_RPi_Pico_TimerInterrupt.h"
#include <WiFiEspAT.h>
#include "ArduinoJson.h"
#include "PicoSoftwareSerial.h"

typedef enum{
  MAIN = 0,
  MENU = 1,
}menu_t;

typedef enum {
    WIFI = 0,
    PROFILE = 1,
}items_main;

#define SCREEN_WIDTH 240
#define SCREEN_HEIGHT 135  // Исправлено: SCREEN_HIGH -> SCREEN_HEIGHT
#define SCREEN_BUF_SIZE (SCREEN_WIDTH * SCREEN_HEIGHT / 10)  // Уменьшить буфер

#define TIMER0_INTERVAL_MS        1000

TFT_eSPI tft;
static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf[SCREEN_BUF_SIZE];

// Исправлено: добавлены переменные для отслеживания состояния кнопок

static bool last_btn1_state = HIGH;
static bool last_btn2_state = HIGH;
static uint32_t btn1_delay = 0;
static uint32_t btn2_delay = 0;
static bool btn1_pressed, btn2_pressed;

lv_obj_t * main_screen;
lv_obj_t * menu_screen;
lv_obj_t * wifi_screen;
menu_t current_screen = MAIN;

lv_group_t * nav_group;

MBED_RPI_PICO_Timer ITimer0(0);

void TimerHandler0(uint alarm_num);
void key_read1(lv_indev_drv_t * drv, lv_indev_data_t * data);
void key_read2(lv_indev_drv_t * drv, lv_indev_data_t * data);

lv_obj_t * create_main_screen();
lv_obj_t * create_menu_screen();
lv_obj_t * create_wifi_screen();

static void switch_to_main_menu(int items);

bool read_hardware_btn1(); 
bool read_hardware_btn2(); 

void scroll_menu(bool down);
static void on_menu_item_click(lv_event_t * e);
static void on_item_focus(lv_event_t * e);
static void on_item_defocus(lv_event_t * e);

uint8_t wifi_init();
bool Send_AT_CMD(const char *cmd);
void printWifiData();
void printMacAddress(byte mac[]);

SoftwareSerial SoftSerial2 = SoftwareSerial(ESP32C3_TX_PIN, ESP32C3_RX_PIN);
WiFiClient client;

#define gradually_light()          \
    for (int i = 0; i < 0xff; i++) \
    {                              \
        delay(5);                  \
        analogWrite(TFT_BL, i);    \
    }

void setup() {
    Serial.begin(115200);
    SoftSerial2.begin(115200);

    pinMode(PIN_PWR_ON, OUTPUT);
    digitalWrite(PIN_PWR_ON, HIGH);

    if(wifi_init()) {
        printWifiData();
    }
    else {
        Serial.println("WIFI faild");
    }

    tft.begin();
    tft.initDMA();
    tft.setSwapBytes(true);
    tft.setRotation(1);
    tft.pushImage(0, 0, 240, 135, lilygo_logo);
    gradually_light();

    lv_init();
    lv_port_init();
    
    nav_group = lv_group_create();
    if(nav_group == NULL) {
        Serial.println("Fail create nav_group");
    }
    else {
        Serial.println("OK create nav_group");
        lv_group_set_default(nav_group);
    }

    main_screen = create_main_screen();
    menu_screen = create_menu_screen();
    // wifi_screen = create_wifi_screen();

    lv_scr_load(main_screen);
    current_screen = MAIN;

    Serial.println("Setup completed");

    pinMode(PIN_TICK_MS, OUTPUT);
    ITimer0.attachInterruptInterval(TIMER0_INTERVAL_MS * 1, TimerHandler0);
}

void loop()
{
    lv_timer_handler();   
    delay(5);
}

// Функция создания главного экрана
lv_obj_t * create_main_screen() {
    lv_obj_t *main_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(main_screen, lv_color_hex(0x1E1E1E), 0);
    
    // Заголовок
    lv_obj_t * title = lv_label_create(main_screen);
    lv_label_set_text(title, "MAIN");
    lv_obj_set_style_text_color(title, lv_color_hex(0x00FF00), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_14, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 10);
    
    // Контейнер для списка меню с прокруткой
    lv_obj_t * menu_list = lv_obj_create(main_screen);
    lv_obj_set_size(menu_list, 200, 100);
    lv_obj_align(menu_list, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_flex_flow(menu_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollbar_mode(menu_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_border_width(menu_list, 0, 0);
    lv_obj_set_style_bg_opa(menu_list, LV_OPA_0, 0);
    
    // Элементы главного меню
    const char* main_items[] = {
        "WiFi",
        "Profile",
        "Status", 
        "Battary",
        "Value",
        "Securety"
    };
    
    for(int i = 0; i < 6; i++) {
        lv_obj_t * btn = lv_btn_create(menu_list);
        lv_obj_set_size(btn, lv_pct(95), 35);
        lv_obj_set_style_radius(btn, 10, 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0x2D2D2D), 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(0x404040), LV_STATE_PRESSED);
        
        lv_obj_t * label = lv_label_create(btn);
        Serial.print("create scroll: ");
        Serial.println(main_items[i]);
        lv_label_set_text(label, main_items[i]);
        lv_obj_set_style_text_color(label, lv_color_white(), 0);
        lv_obj_center(label);
        
        // Добавляем в группу навигации
        lv_group_add_obj(nav_group, btn);
        
        // Обработчик клика
        lv_obj_add_event_cb(btn, on_menu_item_click, LV_EVENT_CLICKED, (void*)(intptr_t)i);
        
        // Подсветка при фокусе
        lv_obj_add_event_cb(btn, on_item_focus, LV_EVENT_FOCUSED, (void*)(intptr_t)i);
        lv_obj_add_event_cb(btn, on_item_defocus, LV_EVENT_DEFOCUSED, (void*)(intptr_t)i);
    }

    uint32_t obj_count = lv_group_get_obj_count(nav_group);
    Serial.print("Objects in group: ");
    Serial.println(obj_count);
    
    return main_screen;
}

// Функция создания меню
lv_obj_t * create_menu_screen() {
    lv_obj_t * screen = lv_obj_create(NULL);
    
    // Заголовок
    lv_obj_t * title = lv_label_create(screen);
    lv_label_set_text(title, "Menu");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);
    
    lv_obj_t * btn_back = lv_btn_create(screen);
    lv_obj_set_size(btn_back, 200, 50);
    lv_obj_align(btn_back, LV_ALIGN_CENTER, 0, 40);
    
    lv_obj_t * label_back = lv_label_create(btn_back);
    lv_label_set_text(label_back, "Main");
    lv_obj_center(label_back);
    
    return screen;
}

// Функция создания главного экрана
lv_obj_t * create_wifi_screen() {
    lv_obj_t *wifi_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(wifi_screen, lv_color_hex(0x1E1E1E), 0);
    
    // Заголовок
    lv_obj_t * title = lv_label_create(wifi_screen);
    lv_label_set_text(title, "WIFI");
    lv_obj_set_style_text_color(title, lv_color_hex(0x00FF00), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_14, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 10);

    lv_obj_t * ip = lv_label_create(wifi_screen);
    lv_label_set_text(ip, "IP Address: ");
    lv_obj_set_style_text_color(title, lv_color_hex(0x00FF00), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_14, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 10);
       
    return wifi_screen;
}

void lv_port_init()
{
    // Исправлено: добавить INPUT_PULLUP
    pinMode(PIN_BOTTON1, INPUT_PULLUP);
    pinMode(PIN_BOTTON2, INPUT_PULLUP);

    lv_disp_draw_buf_init(&draw_buf, buf, NULL, SCREEN_BUF_SIZE);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = SCREEN_WIDTH;
    disp_drv.ver_res = SCREEN_HEIGHT;
    disp_drv.flush_cb = dispaly_flush;
    disp_drv.draw_buf = &draw_buf;
    disp_drv.full_refresh = 1;
    lv_disp_t * disp = lv_disp_drv_register(&disp_drv);
    if (disp == NULL) {
        Serial.println("ERROR: Failed to register display driver!");
    } else {
        Serial.println("Display driver registered successfully");
    }

    static lv_indev_drv_t indev_drv1;
    lv_indev_drv_init(&indev_drv1);
    indev_drv1.type = LV_INDEV_TYPE_ENCODER;
    indev_drv1.read_cb = key_read1;
    lv_indev_t * btn1 = lv_indev_drv_register(&indev_drv1);
    if (btn1 == NULL) {
        Serial.println("ERROR: Failed to register indev driver 1!");
    } else {
        Serial.println("Indev driver 1 registered successfully");
    }

    static lv_indev_drv_t indev_drv2;
    lv_indev_drv_init(&indev_drv2);
    indev_drv2.type = LV_INDEV_TYPE_ENCODER;
    indev_drv2.read_cb = key_read2;
    lv_indev_t * btn2 = lv_indev_drv_register(&indev_drv2);
    if (btn2 == NULL) {
        Serial.println("ERROR: Failed to register indev driver 2!");
    } else {
        Serial.println("Indev driver 2 registered successfully");
    }

    lv_indev_set_group(btn2, nav_group);
}

void dispaly_flush(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p)
{
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);
    tft.startWrite();
    tft.setAddrWindow(area->x1, area->y1, w, h);
    tft.pushPixelsDMA((uint16_t *)color_p, w * h);
    tft.endWrite();
    lv_disp_flush_ready(disp);
}

bool read_hardware_btn1() {
    bool current_btn1 = digitalRead(PIN_BOTTON1);
    bool res = false;

    if (current_btn1 == LOW && last_btn1_state == HIGH) {
        if (millis() - btn1_delay > 200) {
            btn1_pressed = true;
            res = true;
            btn1_delay = millis();

            Serial.println("PIN_BOTTON1 PRESSED");
        }
    }

    last_btn1_state = current_btn1;

    btn1_pressed = false;

    return res;
}

bool read_hardware_btn2() {
    bool current_btn2 = digitalRead(PIN_BOTTON2);
    bool res = false;
    
    if (current_btn2 == LOW && last_btn2_state == HIGH) {
        if (millis() - btn2_delay > 200) {
            btn2_pressed = true;
            res = true;
            btn2_delay = millis();

            Serial.println("PIN_BOTTON2 PRESSED");
        }
    }

    last_btn2_state = current_btn2;

    btn2_pressed = false;

    return res;
}

void key_read1(lv_indev_drv_t * drv, lv_indev_data_t * data)
{
    bool btn1_state = read_hardware_btn1();
    data->state = btn1_state ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;

     data->enc_diff = 0;

    if(data->state == LV_INDEV_STATE_PRESSED) {
        lv_obj_t * focused_obj = lv_group_get_focused(nav_group);
        if(focused_obj != NULL) {
            Serial.println("Group event clicked");
            lv_event_send(focused_obj, LV_EVENT_CLICKED, NULL);
        } 
        else {
            Serial.println("ERR group event don't clicked");
        }
    }
}
void key_read2(lv_indev_drv_t * drv, lv_indev_data_t * data)
{
    bool btn1_state = read_hardware_btn2();
    data->state = btn1_state ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;

    data->enc_diff = 0;

    if(data->state == LV_INDEV_STATE_PRESSED) {
        scroll_menu(1);
    }
}

// Обработчик клика на элементе главного меню
static void on_menu_item_click(lv_event_t * e) {
    Serial.println("click");
    int item_index = (int)(intptr_t)lv_event_get_user_data(e);
    
    const char* main_items[] = {
        "WiFi",
        "Profile",
        "Status", 
        "Battary",
        "Value",
        "Securety"
    };
    
    Serial.print("Выбран пункт: ");
    Serial.println(main_items[item_index]);
    
    // Визуальная обратная связь
    lv_obj_t * btn = lv_event_get_target(e);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x00AA00), LV_STATE_PRESSED);

    switch_to_main_menu(item_index);
}

// Подсветка элемента при фокусе
static void on_item_focus(lv_event_t * e) {
    Serial.println("focus");
    lv_obj_t * btn = lv_event_get_target(e);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x0055AA), 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(0x00FFFF), 0);
    lv_obj_set_style_border_width(btn, 2, 0);
    
    // Автопрокрутка к выбранному элементу
    lv_obj_scroll_to_view(btn, LV_ANIM_ON);
}

// Сброс подсветки при потере фокуса
static void on_item_defocus(lv_event_t * e) {
    Serial.println("defocus");
    lv_obj_t * btn = lv_event_get_target(e);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x2D2D2D), 0);
    lv_obj_set_style_border_width(btn, 0, 0);
}

static void switch_to_main_menu(int items) {
    Serial.print("switch_to_main_menu: ");

    switch(items) {
        case WIFI:
            wifi_screen = create_wifi_screen();
                lv_scr_load_anim(wifi_screen, LV_SCR_LOAD_ANIM_MOVE_LEFT, 300, 0, false);
            break;
    }
    // if(current_screen == MAIN) {
    //     Serial.println("MAIN");
    //     lv_scr_load_anim(menu_screen, LV_SCR_LOAD_ANIM_MOVE_LEFT, 300, 0, false);
    //     current_screen = MENU;        
    // }
    // else if(current_screen == MENU) {
    //     Serial.println("MENU");
    //     lv_scr_load_anim(main_screen, LV_SCR_LOAD_ANIM_MOVE_LEFT, 300, 0, false);
    //     current_screen = MAIN;
    // }
    // else {
    //     Serial.println("NO MENU");
    // }
}

void scroll_menu(bool down) {
    if(current_screen == MAIN) {
        if(down) {
            // Прокрутка вниз
            lv_group_focus_next(nav_group);
            Serial.println("⬇️ Прокрутка вниз");
        } else {
            // Прокрутка вверх  
            lv_group_focus_prev(nav_group);
            Serial.println("⬆️ Прокрутка вверх");
        }
    }
}

bool Send_AT_CMD(const char *cmd) {
  SoftSerial2.println(cmd);
  String acc = "OK\r\n";
  String ack = "";
  uint32_t smap = millis() + 100;
  while (millis() < smap)
  {
    if (SoftSerial2.available() > 0)
    {
      ack += SoftSerial2.readString();
      if (ack.endsWith(acc))
      {
        return true;
      }
    }
  }
  return(0);
}

uint8_t wifi_init() {
  uint8_t err = 0;
  if(Send_AT_CMD("AT")) {
    Serial.println("AT success");
    WiFi.init(SoftSerial2);

    if (WiFi.status() == WL_NO_MODULE)
    {
      Serial.println("Communication with WiFi module failed!");
      return err;
    }
    else {
      WiFi.disconnect();
      WiFi.setPersistent();
      WiFi.endAP();
      int status = WiFi.begin(ssid_home, pass_home);
      if(status == WL_CONNECTED) {
        Serial.println("Connected");
        err = 1;
        return err;
      }
      else {
        Serial.println("Don't Connected");
        return err;
      }
    }
  }
  else {
    return err;
  }
}

void printMacAddress(byte mac[]) {
  for (int i = 5; i >= 0; i--)
  {
    if (mac[i] < 16)
    {
      Serial.print("0");
    }
    Serial.print(mac[i], HEX);
    if (i > 0)
    {
      Serial.print(":");
    }
  }
  Serial.println();
}

void printWifiData() {
    IPAddress ip = WiFi.localIP();
    Serial.print("IP Address: ");
    Serial.println(ip);

    byte mac[6];
    WiFi.macAddress(mac);
    Serial.print("MAC address: ");
    printMacAddress(mac);
}


void TimerHandler0(uint alarm_num) {
    static bool toggle0 = false;

    TIMER_ISR_START(alarm_num);

    lv_tick_inc(1);  // Прошла 1 миллисекунда
    digitalWrite(PIN_TICK_MS, toggle0);
    toggle0 = !toggle0;

    TIMER_ISR_END(alarm_num);

}