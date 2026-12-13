#include <LovyanGFX.hpp>
#include <lvgl.h>

// ==========================================
// 1. 硬體腳位設定 (維持不變)
// ==========================================
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7796  _panel_instance;
  lgfx::Bus_SPI       _bus_instance;
  lgfx::Light_PWM     _light_instance;
  lgfx::Touch_FT5x06  _touch_instance;

public:
  LGFX(void) {
    {
      auto cfg = _bus_instance.config();
      cfg.spi_host = SPI2_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = 40000000;
      cfg.freq_read  = 16000000;
      cfg.spi_3wire  = false;
      cfg.use_lock   = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = 12;
      cfg.pin_mosi = 11;
      cfg.pin_miso = -1;
      cfg.pin_dc   = 14;
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }
    {
      auto cfg = _panel_instance.config();
      cfg.pin_cs           = 10;
      cfg.pin_rst          = 9;
      cfg.pin_busy         = -1;
      cfg.panel_width      = 320;
      cfg.panel_height     = 480;
      cfg.offset_x         = 0;
      cfg.offset_y         = 0;
      cfg.invert           = false;
      cfg.rgb_order        = false;
      _panel_instance.config(cfg);
    }
    {
      auto cfg = _light_instance.config();
      cfg.pin_bl = 13;
      cfg.invert = false;
      cfg.freq   = 44100;
      cfg.pwm_channel = 7;
      _light_instance.config(cfg);
      _panel_instance.setLight(&_light_instance);
    }
    {
      auto cfg = _touch_instance.config();
      cfg.x_min      = 0;
      cfg.x_max      = 319;
      cfg.y_min      = 0;
      cfg.y_max      = 479;
      cfg.pin_int    = 15;
      cfg.pin_rst    = 16;
      cfg.bus_shared = false;
      cfg.i2c_port   = 0;
      cfg.i2c_addr   = 0x38;
      cfg.pin_sda    = 17;
      cfg.pin_scl    = 18;
      cfg.freq       = 400000;
      _touch_instance.config(cfg);
      _panel_instance.setTouch(&_touch_instance);
    }
    setPanel(&_panel_instance);
  }
};

LGFX lcd;

// ==========================================
// 2. 直式螢幕解析度設定 (320 x 480)
// ==========================================
static const uint16_t screenWidth  = 320;
static const uint16_t screenHeight = 480;
static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf[screenWidth * 20];

void my_disp_flush(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p) {
  uint32_t w = (area->x2 - area->x1 + 1);
  uint32_t h = (area->y2 - area->y1 + 1);

  lcd.startWrite();
  lcd.setAddrWindow(area->x1, area->y1, w, h);
  lcd.writePixels((lgfx::rgb565_t *)&color_p->full, w * h);
  lcd.endWrite();

  lv_disp_flush_ready(disp);
}

// 防水觸控讀取（連續 2 幀穩定確認，兼顧直覺反應與抗水珠跳動）
void my_touchpad_read(lv_indev_drv_t *indev_drv, lv_indev_data_t *data) {
  static uint16_t last_x = 0, last_y = 0;
  static uint8_t valid_count = 0;
  uint16_t touchX, touchY;

  if (lcd.getTouch(&touchX, &touchY)) {
    if (abs((int)touchX - (int)last_x) < 20 && abs((int)touchY - (int)last_y) < 20) {
      valid_count++;
    } else {
      valid_count = 1;
    }
    last_x = touchX;
    last_y = touchY;

    if (valid_count >= 2) {
      data->state = LV_INDEV_STATE_PR;
      data->point.x = touchX;
      data->point.y = touchY;
      return;
    }
  } else {
    valid_count = 0;
  }

  data->state = LV_INDEV_STATE_REL;
  data->point.x = last_x;
  data->point.y = last_y;
}

// ==========================================
// 3. 絞盤控制變數與 UI 元件指標
// ==========================================
long current_steps = 0;
long target_steps  = 0;
bool is_running    = false;
const float STEPS_PER_METER = 1000.0f; // 假設每 1000 步 = 1 公尺，可依實際機構修改

lv_obj_t *label_cur_val;
lv_obj_t *label_tgt_val;
lv_obj_t *badge_running;
lv_obj_t *badge_stopped;

// 更新畫面數值與狀態燈
void update_winch_display() {
  char buf_cur[48];
  float meters = current_steps / STEPS_PER_METER;
  snprintf(buf_cur, sizeof(buf_cur), "%ld\n(%.2f m)", current_steps, meters);
  lv_label_set_text(label_cur_val, buf_cur);

  char buf_tgt[24];
  snprintf(buf_tgt, sizeof(buf_tgt), "%ld", target_steps);
  lv_label_set_text(label_tgt_val, buf_tgt);

  if (is_running) {
    lv_obj_set_style_bg_color(badge_running, lv_color_hex(0x00A8E8), 0);
    lv_obj_set_style_text_color(badge_running, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_color(badge_stopped, lv_color_hex(0x2B2B2B), 0);
    lv_obj_set_style_text_color(badge_stopped, lv_color_hex(0x777777), 0);
  } else {
    lv_obj_set_style_bg_color(badge_running, lv_color_hex(0x2B2B2B), 0);
    lv_obj_set_style_text_color(badge_running, lv_color_hex(0x777777), 0);
    lv_obj_set_style_bg_color(badge_stopped, lv_color_hex(0xD84315), 0);
    lv_obj_set_style_text_color(badge_stopped, lv_color_hex(0xFFFFFF), 0);
  }
}

// --- 事件回呼函式區 ---

// 1. Reset 按鈕（防誤觸：需長按 0.8 秒才歸零）
static void btn_reset_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_LONG_PRESSED) {
    current_steps = 0;
    update_winch_display();
  }
}

// 2. Target step 減少 (↓) 與增加 (↑)（支援單擊與長按連續加減）
static void btn_step_down_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_CLICKED || code == LV_EVENT_LONG_PRESSED_REPEAT) {
    target_steps -= (code == LV_EVENT_LONG_PRESSED_REPEAT) ? 100 : 10;
    if (target_steps < 0) target_steps = 0;
    update_winch_display();
  }
}

static void btn_step_up_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_CLICKED || code == LV_EVENT_LONG_PRESSED_REPEAT) {
    target_steps += (code == LV_EVENT_LONG_PRESSED_REPEAT) ? 100 : 10;
    update_winch_display();
  }
}

// 3. Go 啟動按鈕
static void btn_go_cb(lv_event_t *e) {
  if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    is_running = true;
    update_winch_display();
    // TODO: 在此發送啟動馬達指令至 target_steps
  }
}

// 4. Stop 急停按鈕（單擊立即觸發，保障安全）
static void btn_stop_cb(lv_event_t *e) {
  if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
    is_running = false;
    update_winch_display();
    // TODO: 在此發送馬達緊急煞車指令
  }
}

// 5. Free Control 手動微調（按住時運轉，放開即停）
static void btn_free_minus_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSING) {
    is_running = true;
    current_steps -= 5;
    if (current_steps < 0) current_steps = 0;
    update_winch_display();
  } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
    is_running = false;
    update_winch_display();
  }
}

static void btn_free_plus_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSING) {
    is_running = true;
    current_steps += 5;
    update_winch_display();
  } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
    is_running = false;
    update_winch_display();
  }
}

// ==========================================
// 4. 建立直式 Winch Control 介面 (320 x 480)
// ==========================================
void build_winch_ui() {
  lv_obj_t *scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x121212), 0); // 深黑背景

  // --- 1. 頂部標題列 ---
  lv_obj_t *header = lv_obj_create(scr);
  lv_obj_set_size(header, 320, 42);
  lv_obj_align(header, LV_ALIGN_TOP_MID, 0, 0);
  lv_obj_set_style_bg_color(header, lv_color_hex(0x262626), 0);
  lv_obj_set_style_border_width(header, 0, 0);
  lv_obj_set_style_radius(header, 0, 0);
  lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *title = lv_label_create(header);
  lv_label_set_text(title, "Winch Control");
  lv_obj_set_style_text_color(title, lv_color_hex(0xE0E0E0), 0);
  lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
  lv_obj_align(title, LV_ALIGN_LEFT_MID, 0, 0);

  lv_obj_t *btn_home = lv_btn_create(header);
  lv_obj_set_size(btn_home, 72, 30);
  lv_obj_align(btn_home, LV_ALIGN_RIGHT_MID, 4, 0);
  lv_obj_set_style_bg_color(btn_home, lv_color_hex(0x333333), 0);
  lv_obj_set_style_border_color(btn_home, lv_color_hex(0x777777), 0);
  lv_obj_set_style_border_width(btn_home, 1, 0);
  lv_obj_set_style_radius(btn_home, 4, 0);
  lv_obj_t *lbl_home = lv_label_create(btn_home);
  lv_label_set_text(lbl_home, "home");
  lv_obj_center(lbl_home);

  // --- 2. Current steps 區塊 ---
  lv_obj_t *lbl_cur_title = lv_label_create(scr);
  lv_label_set_text(lbl_cur_title, "Current steps");
  lv_obj_set_style_text_color(lbl_cur_title, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_font(lbl_cur_title, &lv_font_montserrat_20, 0);
  lv_obj_align(lbl_cur_title, LV_ALIGN_TOP_MID, 0, 48);

  lv_obj_t *card_cur = lv_obj_create(scr);
  lv_obj_set_size(card_cur, 304, 68);
  lv_obj_align(card_cur, LV_ALIGN_TOP_MID, 0, 74);
  lv_obj_set_style_bg_color(card_cur, lv_color_hex(0x2B2B2B), 0);
  lv_obj_set_style_border_width(card_cur, 0, 0);
  lv_obj_set_style_radius(card_cur, 14, 0);
  lv_obj_set_style_pad_all(card_cur, 4, 0);
  lv_obj_clear_flag(card_cur, LV_OBJ_FLAG_SCROLLABLE);

  // Reset 按鈕
  lv_obj_t *btn_reset = lv_btn_create(card_cur);
  lv_obj_set_size(btn_reset, 68, 60);
  lv_obj_align(btn_reset, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_set_style_bg_color(btn_reset, lv_color_hex(0x00A8E8), 0);
  lv_obj_set_style_radius(btn_reset, 12, 0);
  lv_obj_add_event_cb(btn_reset, btn_reset_cb, LV_EVENT_ALL, NULL);
  lv_obj_t *lbl_rst = lv_label_create(btn_reset);
  lv_label_set_text(lbl_rst, "reset");
  lv_obj_center(lbl_rst);

  // 中間當前步數與公尺數
  label_cur_val = lv_label_create(card_cur);
  lv_label_set_text(label_cur_val, "0\n(0.00 m)");
  lv_obj_set_style_text_align(label_cur_val, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(label_cur_val, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_font(label_cur_val, &lv_font_montserrat_20, 0);
  lv_obj_align(label_cur_val, LV_ALIGN_CENTER, -10, 0);

  // 右側 running / Stopped 狀態標籤
  badge_running = lv_obj_create(card_cur);
  lv_obj_set_size(badge_running, 78, 26);
  lv_obj_align(badge_running, LV_ALIGN_TOP_RIGHT, -2, 2);
  lv_obj_set_style_border_width(badge_running, 0, 0);
  lv_obj_set_style_radius(badge_running, 4, 0);
  lv_obj_clear_flag(badge_running, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *lbl_run = lv_label_create(badge_running);
  lv_label_set_text(lbl_run, "running");
  lv_obj_center(lbl_run);

  badge_stopped = lv_obj_create(card_cur);
  lv_obj_set_size(badge_stopped, 78, 26);
  lv_obj_align(badge_stopped, LV_ALIGN_BOTTOM_RIGHT, -2, -2);
  lv_obj_set_style_border_width(badge_stopped, 0, 0);
  lv_obj_set_style_radius(badge_stopped, 4, 0);
  lv_obj_clear_flag(badge_stopped, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *lbl_stp = lv_label_create(badge_stopped);
  lv_label_set_text(lbl_stp, "Stopped");
  lv_obj_center(lbl_stp);

  // --- 3. Target step 設定列 ---
  lv_obj_t *lbl_tgt_title = lv_label_create(scr);
  lv_label_set_text(lbl_tgt_title, "Target step");
  lv_obj_set_style_text_color(lbl_tgt_title, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_font(lbl_tgt_title, &lv_font_montserrat_20, 0);
  lv_obj_align(lbl_tgt_title, LV_ALIGN_TOP_MID, 0, 150);

  lv_obj_t *card_tgt = lv_obj_create(scr);
  lv_obj_set_size(card_tgt, 304, 68);
  lv_obj_align(card_tgt, LV_ALIGN_TOP_MID, 0, 176);
  lv_obj_set_style_bg_color(card_tgt, lv_color_hex(0x2B2B2B), 0);
  lv_obj_set_style_border_width(card_tgt, 0, 0);
  lv_obj_set_style_radius(card_tgt, 34, 0); // 兩端全圓角膠囊底框
  lv_obj_set_style_pad_all(card_tgt, 2, 0);
  lv_obj_clear_flag(card_tgt, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t *btn_down = lv_btn_create(card_tgt);
  lv_obj_set_size(btn_down, 64, 64);
  lv_obj_align(btn_down, LV_ALIGN_LEFT_MID, 0, 0);
  lv_obj_set_style_bg_color(btn_down, lv_color_hex(0x454545), 0);
  lv_obj_set_style_radius(btn_down, LV_RADIUS_CIRCLE, 0);
  lv_obj_add_event_cb(btn_down, btn_step_down_cb, LV_EVENT_ALL, NULL);
  lv_obj_t *lbl_dn = lv_label_create(btn_down);
  lv_label_set_text(lbl_dn, LV_SYMBOL_DOWN);
  lv_obj_set_style_text_font(lbl_dn, &lv_font_montserrat_20, 0);
  lv_obj_center(lbl_dn);

  label_tgt_val = lv_label_create(card_tgt);
  lv_label_set_text(label_tgt_val, "0");
  lv_obj_set_style_text_color(label_tgt_val, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_font(label_tgt_val, &lv_font_montserrat_20, 0);
  lv_obj_center(label_tgt_val);

  lv_obj_t *btn_up = lv_btn_create(card_tgt);
  lv_obj_set_size(btn_up, 64, 64);
  lv_obj_align(btn_up, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_set_style_bg_color(btn_up, lv_color_hex(0x454545), 0);
  lv_obj_set_style_radius(btn_up, LV_RADIUS_CIRCLE, 0);
  lv_obj_add_event_cb(btn_up, btn_step_up_cb, LV_EVENT_ALL, NULL);
  lv_obj_t *lbl_up = lv_label_create(btn_up);
  lv_label_set_text(lbl_up, LV_SYMBOL_UP);
  lv_obj_set_style_text_font(lbl_up, &lv_font_montserrat_20, 0);
  lv_obj_center(lbl_up);

  // --- 4. Go 與 Stop 大膠囊按鈕 ---
  lv_obj_t *btn_go = lv_btn_create(scr);
  lv_obj_set_size(btn_go, 304, 58);
  lv_obj_align(btn_go, LV_ALIGN_TOP_MID, 0, 254);
  lv_obj_set_style_bg_color(btn_go, lv_color_hex(0x00A8E8), 0);
  lv_obj_set_style_radius(btn_go, 29, 0);
  lv_obj_add_event_cb(btn_go, btn_go_cb, LV_EVENT_ALL, NULL);
  lv_obj_t *lbl_go = lv_label_create(btn_go);
  lv_label_set_text(lbl_go, "Go");
  lv_obj_set_style_text_font(lbl_go, &lv_font_montserrat_20, 0);
  lv_obj_center(lbl_go);

  lv_obj_t *btn_stop = lv_btn_create(scr);
  lv_obj_set_size(btn_stop, 304, 58);
  lv_obj_align(btn_stop, LV_ALIGN_TOP_MID, 0, 320);
  lv_obj_set_style_bg_color(btn_stop, lv_color_hex(0x6E6E6E), 0);
  lv_obj_set_style_radius(btn_stop, 29, 0);
  lv_obj_add_event_cb(btn_stop, btn_stop_cb, LV_EVENT_ALL, NULL);
  lv_obj_t *lbl_stop = lv_label_create(btn_stop);
  lv_label_set_text(lbl_stop, "Stop");
  lv_obj_set_style_text_font(lbl_stop, &lv_font_montserrat_20, 0);
  lv_obj_center(lbl_stop);

  // --- 5. Free Control 手動微調區 ---
  lv_obj_t *lbl_free_title = lv_label_create(scr);
  lv_label_set_text(lbl_free_title, "Free Control");
  lv_obj_set_style_text_color(lbl_free_title, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_font(lbl_free_title, &lv_font_montserrat_20, 0);
  lv_obj_align(lbl_free_title, LV_ALIGN_TOP_MID, 0, 386);

  // 左側 "-" 按鈕（左側圓角、右側直角）
  lv_obj_t *btn_minus = lv_btn_create(scr);
  lv_obj_set_size(btn_minus, 96, 56);
  lv_obj_align(btn_minus, LV_ALIGN_BOTTOM_LEFT, 8, -8);
  lv_obj_set_style_bg_color(btn_minus, lv_color_hex(0x454545), 0);
  lv_obj_set_style_radius(btn_minus, 20, 0);
  lv_obj_add_event_cb(btn_minus, btn_free_minus_cb, LV_EVENT_ALL, NULL);
  lv_obj_t *lbl_minus = lv_label_create(btn_minus);
  lv_label_set_text(lbl_minus, "-");
  lv_obj_set_style_text_font(lbl_minus, &lv_font_montserrat_20, 0);
  lv_obj_center(lbl_minus);

  // 中間 "STOP" 方角按鈕
  lv_obj_t *btn_free_stop = lv_btn_create(scr);
  lv_obj_set_size(btn_free_stop, 96, 56);
  lv_obj_align(btn_free_stop, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_obj_set_style_bg_color(btn_free_stop, lv_color_hex(0x454545), 0);
  lv_obj_set_style_radius(btn_free_stop, 4, 0);
  lv_obj_add_event_cb(btn_free_stop, btn_stop_cb, LV_EVENT_ALL, NULL);
  lv_obj_t *lbl_fstop = lv_label_create(btn_free_stop);
  lv_label_set_text(lbl_fstop, "STOP");
  lv_obj_set_style_text_font(lbl_fstop, &lv_font_montserrat_20, 0);
  lv_obj_center(lbl_fstop);

  // 右側 "+" 按鈕
  lv_obj_t *btn_plus = lv_btn_create(scr);
  lv_obj_set_size(btn_plus, 96, 56);
  lv_obj_align(btn_plus, LV_ALIGN_BOTTOM_RIGHT, -8, -8);
  lv_obj_set_style_bg_color(btn_plus, lv_color_hex(0x454545), 0);
  lv_obj_set_style_radius(btn_plus, 20, 0);
  lv_obj_add_event_cb(btn_plus, btn_free_plus_cb, LV_EVENT_ALL, NULL);
  lv_obj_t *lbl_plus = lv_label_create(btn_plus);
  lv_label_set_text(lbl_plus, "+");
  lv_obj_set_style_text_font(lbl_plus, &lv_font_montserrat_20, 0);
  lv_obj_center(lbl_plus);

  update_winch_display();
}

void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.setRotation(0); // 設為直向顯示 (320 x 480)，若上下顛倒請改成 2
  lcd.setBrightness(255);

  lv_init();
  lv_disp_draw_buf_init(&draw_buf, buf, NULL, screenWidth * 20);

  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res  = screenWidth;
  disp_drv.ver_res  = screenHeight;
  disp_drv.flush_cb = my_disp_flush;
  disp_drv.draw_buf = &draw_buf;
  lv_disp_drv_register(&disp_drv);

  static lv_indev_drv_t indev_drv;
  lv_indev_drv_init(&indev_drv);
  indev_drv.type    = LV_INDEV_TYPE_POINTER;
  indev_drv.read_cb = my_touchpad_read;
  lv_indev_drv_register(&indev_drv);

  build_winch_ui();
}

void loop() {
  lv_timer_handler();
  delay(5);
}
