#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "filmuala.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lautar.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <array>
#include <cstdint>

const int LCD_RS = 14;
const int LCD_E = 27;
const int LCD_D4 = 13;
const int LCD_D5 = 26;
const int LCD_D6 = 25;
const int LCD_D7 = 23;

constexpr gpio_num_t TRIG_PIN = GPIO_NUM_22;
constexpr gpio_num_t ECHO_PIN = GPIO_NUM_21;
constexpr gpio_num_t BUZZER_PIN = GPIO_NUM_19;
constexpr adc_channel_t LDR_ADC_CHANNEL = ADC_CHANNEL_0;

constexpr int MAX_NOTES = 64;
constexpr float DIST_MIN_CM = 4.0f;
constexpr float DIST_MAX_CM = 34.0f;
constexpr float DIST_DETECT_CM = 45.0f;

constexpr float DRUM_DROP_THRESHOLD = 150.0f;
constexpr int64_t DRUM_COOLDOWN_US = 260000;
constexpr int64_t NOTE_RING_US = 1000000;

const char *SONG_RTTTL = nullptr;


constexpr std::array<const char*, 7> SONGS = {
    "CantinaBand2:d=4,o=6,b=260:4a6,4d7,4a6,4d7,8a6,4d7,8a6,8a3,8g#6,4a6.,8g#6,8a6,8g6,8a3,8f#6,8g6,8f#6,4f6.,8d6,4c4,4p,4a6,4d7,4a6,4d7,8a6,4d7,8a6,8a3,8g#6,4a6,8g6,8g3,4g6,8g3,8f#6,4g6,8c7,4a#6,4a6,4g6.,4a6,4d7,4a6,4d7,8a6,4d7,8a6,8a3,8g#6,4a6,8c7,8g3,4c7,8g3,8a6,4g6,4f6.,8d6,4c4,4p,2d6,2f6,2a6,2c7,4d#7,4d7,8g#6,4a6,8f6,4f4,4e4,4d4,4c4,8d4,4a7,8f7,8a7,8a3,4a6,8d4,4a7,8f7,8a7,8a3,4a6,8d4,4a7,8f7,8g#7,4a7,8f7,4d4,8a6,8d7,4p,4a6,8d4,4a7,8f7,8a7,8a3,4a6,8d4,4a7,8f7,8a7,8a3,4a6,8d4,4a7,8f7,8g#7,4a7,8g7,4d#4,4e6,2c7,8d4,4a7,8f7,8a7,8a3,4a6,8d4,4a7,8f7,8a7,8a3,4a6,8d4,4a7,8f7,8g#7,4a7,8f7,4d4,8a6,8d7,4a3,4a6,8a#6,8d7,4f7,8b6,8d7,4f7,8g#7,4a7,8d7,8p,8d4,4d6.,8f6,8a#6,8d7,8g#6,4a6,8f6,4p,4e4,4d4,4c4,4f5,8c4,8g#5,8a#3,8f5,4g5,8g3,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8c4,8g#5,8a#3,8f5,4g5,8g3,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8c4,8g#5,8a#3,8f5,4g5,8g3,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8g#5,8f5,8g5,8f5,8g#5,8f5,8g5,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8d5,8g#5,8d5,8f5,4g5,8g3,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8d5,8g#5,8d5,8f5,4g5,8g3,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8d5,8g#5,8d5,8f5,4g5,8g3,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8g#5,8f5,4g#5.,8f5,8d4,2p.,8p,4a6,4d7,4a6,4d7,8a6,4d7,8a6,8a3,8g#6,4a6.,8g#6,8a6,8g6,8a3,8f#6,8g6,8f#6,4f6.,8d6,4c4,4p,4a6,4d7,4a6,4d7,8a6,4d7,8a6,8a3,8g#6,4a6,8g6,8g3,4g6,8g3,8f#6,4g6,8c7,4a#6,4a6,4g6.,4a6,4d7,4a6,4d7,8a6,4d7,8a6,8a3,8g#6,4a6,8c7,8g3,4c7,8g3,8a6,4g6,4f6.,8d6,4c4,4p,2d6,2f6,2a6,2c7,4d#7,4d7,8g#6,4a6,8f6,4f4,4e4,4d4,4c4,8d4,4a7,8f7,8a7,8a3,4a6,8d4,4a7,8f7,8a7,8a3,4a6,8d4,4a7,8f7,8g#7,4a7,8f7,4d4,8a6,8d7,4p,4a6,8d4,4a7,8f7,8a7,8a3,4a6,8d4,4a7,8f7,8a7,8a3,4a6,8d4,4a7,8f7,8g#7,4a7,8g7,4d#4,4e6,2c7,8d4,4a7,8f7,8a7,8a3,4a6,8d4,4a7,8f7,8a7,8a3,4a6,8d4,4a7,8f7,8g#7,4a7,8f7,4d4,8a6,8d7,4a3,4a6,8a#6,8d7,4f7,8b6,8d7,4f7,8g#7,4a7,8d7,8p,8d4,4d6.,8f6,8a#6,8d7,8g#6,4a6,8f6,4p,4e4,4d4,4c4,4f5,8c4,8g#5,8a#3,8f5,4g5,8g3,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8c4,8g#5,8a#3,8f5,4g5,8g3,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8c4,8g#5,8a#3,8f5,4g5,8g3,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8g#5,8f5,8g5,8f5,8g#5,8f5,8g5,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8d5,8g#5,8d5,8f5,4g5,8g3,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8d5,8g#5,8d5,8f5,4g5,8g3,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8d5,8g#5,8d5,8f5,4g5,8g3,8f5,8g#5,8f5,8g5,8f5,8g#5,8d5,4f5,8g#5,8f5,4g#5.,8f5,8d4,2p.,8p,4c6,8p,8e6,4g4,4g6,8c4,2g6,8g6,8e6,8c6,2f6,8c4,4g6,8a6,4f4,8p,8e4,4p,4d4,2e6,4g6.,8c6,8c4,4e6,8c6,4e6,4g6,2f6,8c4,4g6,8a6,4d4,8p,8f#4,4p,4a4,2a#6,4d7,8a#6,8c#7,8b3,8c#7,4a#6,4c#7,4a#6,2f6,8f6,4g#6,8d7,4d4,8p,8d4,4p,4f#4,8g4,4a#5,8d6,2g6,8c4,4e6,8c4,2e6,8f4,2f6.,8f6,8f4,2f6.,8f6,4c6,8e7,8e6,2d7,2c7,8g6,4a#7.,2a7,2g7,2f7,8p,8f7,4d4,2e7,2d7,2c7,16e6.,32c7,4a#7.,2a7,2g7,2f#7,8p,4d6.,2a#6,2d7,8d6,8c#7,4b6,8c#7,4d7.,8f6,8a6,4c7,8f6,4c#7,4d7.,8p,8d4,8p,8d7,4f#4,8f7,8a7,8d7,8f7,8a#6,8d7,8g6,8a#6,8e7,8g7,8c7,8e7,8a#6,8c7,8g6,8c7,8f6,8c7,4f6.,8c#7,4f6,4f7,2f6.,8g#6,8g6,8g#6,8g6,8g#6,8g6,8g#6,8g6,8g#6,4c#7,8g#6,4c#7,8g#6,8c#7,8c#5,8g#6,8a#6,8b6,8c7,8b6,8a#6,8g#4,8g#6,8g6,8g#6,8g6,8g#6,8g6,8g#6,8g6,8g#6,4c#7,8g#6,4c#7,8g#6,8a6,8a#6,8a6,4a#6,8f4,8a6,8a#6,8a6,8a#6,8a6,8a#6,8b6,8c7,8b4,8f#6,8g6,8g#6,8g6,8g#6,8g6,8g#6,8g6,8g#6,8g6,8g#6,4c#7,8g#6,4c#7,8g#6,8a6,8a#6,8a6,4a#6,8g3,8a6,8a#6,8b6,8c7,8g6,8e6,8c6,8e4,8c6,8c#6,8c6,8c#6,4a#5,8c#6,8e6,4c#6,8e6,8f6,8e6,8f6,8f#6,8g6,4c6,8g6,8g#6,8g6,8g#6,8a6,8a#6,8a6,8a#6,8b6,4c7,4p,4c7,4p,4c7,4p,4c7,4p,4c7,2e7,8f7,8c#7,8g#6,8f6,8e6,8d#6,8d6,8p,8g4,8g6,4c7.,8g6,4c7.,8b6,4c7.,8b6,2c7,8c#7,8e6,4c#7,8g#3,8e6,8c#7,8e6,8c#7,8e6,8c#7,8e6,8d#6,4c7.,8c#7,8e6,4c#7,8g#3,8e6,8c#7,8e6,8c#7,8e6,8c#7,8e6,8d#6,4c7.,8c#7,8e6,4c#7,8d#4,8e6,8c#7,8e6,8c#7,8e6,8c#7,8e6,8d#6,4c7,8b5,8a#5,8c#6,8f#6,8a#6,8c6,8e6,8g6,8c7,8c#7,4c#6,8c6,4c#6,2p,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,8a5,8f5,8d5,4p.,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,8a5,8f5,8d5,4p.,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,16a5,16a#5,8a5,8f5,8d5,4p,2a5.,8a5,8p,2a5.,8a5,4a6,4d7,4a6,4d7,8a6,4d7,8a6,8a3,8g#6,4a6.,8g#6,8a6,8g6,8a3,8f#6,8g6,8f#6,4f6.,8d6,4c4,4p,4a6,4d7,4a6,4d7,8a6,4d7,8a6,8a3,8g#6,4a6,8g6,8g3,4g6,8g3,8f#6,4g6,8c7,4a#6,4a6,4g6.,4a6,4d7,4a6,4d7,8a6,4d7,8a6,8a3,8g#6,4a6,8c7,8g3,4c7,8g3,8a6,4g6,4f6.,8d6,4c4,4p,2d6,2f6,2a6,2c7,4d#7,4d7,8g#6,4a6,8f6,4f4,4e4,4d4,4c4",
    "furelise:d=8,o=5,b=125:e6,d#6,e6,d#6,e6,b,d6,c6,4a,p,c,e,a,4b,p,e,g#,b,4c6,p,e,e6,d#6,e6,d#6,e6,b,d6,c6,4a,p,c,e,a,4b,p,e,c6,b,2a",
    "mountain:d=4,o=5,b=140:8e,8f#,8g,8a,8b,8g,4b,8a#,8f#,4a#,8a,8f,4a,8e,8f#,8g,8a,8b,8g,8b,8e6,8d6,8b,8g,8b,4d6",
    "joy:d=4,o=5,b=140:e,e,f,g,g,f,e,d,c,c,d,e,e,d,2d,e,e,f,g,g,f,e,d,c,c,d,e,d,c,2c",
    "nokia:d=4,o=5,b=180:8e6,8d6,f#,g#,8c#6,8b,d,e,8b,8a,c#,e,2a",
    "tannenbaum:d=8,o=5,b=100:4d,g.,16g,4g.,a,b.,16b,4b.,b,a,b,4c6,4f#,4a,2g",
    "wishyou:d=4,o=5,b=160:d,g,8g,8a,8g,8f#,e,e,e,a,8a,8b,8a,8g,f#,d,d,b,8b,8c6,8b,8a,g,e,8d,8d,e,a,f#,2g."
};


// const char* SONG_RTTTL =
// "wishyou:d=4,o=5,b=160:d,g,8g,8a,8g,8f#,e,e,e,a,8a,8b,8a,8g,f#,d,d,b,8b,8c6,8b,8a,g,e,8d,8d,e,a,f#,2g.";
const char *VICTORY_RTTTL = "Win:d=16,o=5,b=160:c,e,g,8c6,g,4c6";

const char *NOTE_NAMES[12] = {"C",  "C#", "D",  "D#", "E",  "F",
                              "F#", "G",  "G#", "A",  "A#", "B"};

constexpr uint32_t BASE_FREQ[12] = {262, 277, 294, 311, 330, 349,
                                    370, 392, 415, 440, 466, 494};

const byte GLYPH_CURSOR[8] = {0b00100, 0b01110, 0b11111, 0b00100,
                              0b00100, 0b00100, 0b00000, 0b00000};

const byte GLYPH_LOCKED[8] = {0b00100, 0b01110, 0b11111, 0b11011,
                              0b11111, 0b01110, 0b00100, 0b00000};

struct SongNote {
  int semitone;
  int octave;
  int durationMs;
};

typedef enum { STATE_MENU, STATE_PLAYING, STATE_FINISHED }GameState;

LcdDisplay lcd(LCD_RS, LCD_E, LCD_D4, LCD_D5, LCD_D6, LCD_D7);

static adc_oneshot_unit_handle_t adcHandle = nullptr;
static volatile int64_t echoRiseUs = 0;
static volatile int64_t echoDurationUs = -1;
static volatile int64_t lastEchoUs = 0;

static SongNote songNotes[MAX_NOTES];
static int totalNotes = 0;
static int totalSongIdealMs = 0;

static void IRAM_ATTR onEchoEdge(void *) {
  int lvl = gpio_get_level(ECHO_PIN);
  int64_t now = esp_timer_get_time();
  if (lvl == 1) {
    if (echoRiseUs == 0) {
      echoRiseUs = now;
    }
  } else if (echoRiseUs > 0) {
    int64_t dt = now - echoRiseUs;
    if (dt >= 120 && dt <= 30000) {
      echoDurationUs = dt;
      lastEchoUs = now;
      echoRiseUs = 0;
    }
  }
}

static void triggerUltrasonic() {
  echoRiseUs = 0;
  gpio_set_level(TRIG_PIN, 0);
  esp_rom_delay_us(2);
  gpio_set_level(TRIG_PIN, 1);
  esp_rom_delay_us(10);
  gpio_set_level(TRIG_PIN, 0);
}

static float readLdrAdc() {
  int sum = 0;
  for (int i = 0; i < 8; ++i) {
    int val = 0;
    adc_oneshot_read(adcHandle, LDR_ADC_CHANNEL, &val);
    sum += val;
  }
  return sum * 0.125f;
}

static void initHardware() {
  gpio_config_t outConf = {};
  outConf.intr_type = GPIO_INTR_DISABLE;
  outConf.mode = GPIO_MODE_OUTPUT;
  outConf.pin_bit_mask = (1ULL << TRIG_PIN);
  outConf.pull_down_en = GPIO_PULLDOWN_DISABLE;
  outConf.pull_up_en = GPIO_PULLUP_DISABLE;
  gpio_config(&outConf);
  gpio_set_level(TRIG_PIN, 0);

  gpio_config_t echoConf = {};
  echoConf.intr_type = GPIO_INTR_ANYEDGE;
  echoConf.mode = GPIO_MODE_INPUT;
  echoConf.pin_bit_mask = (1ULL << ECHO_PIN);
  echoConf.pull_down_en = GPIO_PULLDOWN_DISABLE;
  echoConf.pull_up_en = GPIO_PULLUP_DISABLE;
  gpio_config(&echoConf);

  esp_err_t isrErr = gpio_install_isr_service(0);
  if (isrErr != ESP_OK && isrErr != ESP_ERR_INVALID_STATE) {
    ESP_ERROR_CHECK(isrErr);
  }
  ESP_ERROR_CHECK(gpio_isr_handler_add(ECHO_PIN, onEchoEdge, nullptr));

  adc_oneshot_unit_init_cfg_t initCfg = {};
  initCfg.unit_id = ADC_UNIT_1;
  initCfg.clk_src = ADC_RTC_CLK_SRC_DEFAULT;
  initCfg.ulp_mode = ADC_ULP_MODE_DISABLE;
  ESP_ERROR_CHECK(adc_oneshot_new_unit(&initCfg, &adcHandle));

  adc_oneshot_chan_cfg_t chanCfg = {};
  chanCfg.atten = ADC_ATTEN_DB_12;
  chanCfg.bitwidth = ADC_BITWIDTH_DEFAULT;
  ESP_ERROR_CHECK(
      adc_oneshot_config_channel(adcHandle, LDR_ADC_CHANNEL, &chanCfg));
}

static int parseSong(const char *p) {
  totalNotes = 0;
  totalSongIdealMs = 0;

  while (*p && *p != ':')
    p++;
  if (!*p)
    return 0;
  p++;

  int defDur = 4, defOct = 5, bpm = 120;
  while (*p && *p != ':') {
    while (*p == ' ' || *p == ',')
      p++;
    if (*p == 'd' && *(p + 1) == '=') {
      p += 2;
      defDur = detail::parseInt(p);
    } else if (*p == 'o' && *(p + 1) == '=') {
      p += 2;
      defOct = detail::parseInt(p);
    } else if (*p == 'b' && *(p + 1) == '=') {
      p += 2;
      bpm = detail::parseInt(p);
    } else {
      while (*p && *p != ',' && *p != ':')
        p++;
    }
  }
  if (!*p)
    return 0;
  p++;

  if (bpm <= 0)
    bpm = 120;
  if (defDur <= 0)
    defDur = 4;
  int wholeNoteMs = (60000 * 4) / bpm;

  while (*p && totalNotes < MAX_NOTES) {
    while (*p == ' ' || *p == ',')
      p++;
    if (!*p)
      break;

    int dur = detail::parseInt(p);
    if (dur <= 0)
      dur = defDur;

    char c = *p;
    if (c >= 'A' && c <= 'Z')
      c += ('a' - 'A');
    if (c)
      p++;

    int semi = -1;
    switch (c) {
    case 'c':
      semi = 0;
      break;
    case 'd':
      semi = 2;
      break;
    case 'e':
      semi = 4;
      break;
    case 'f':
      semi = 5;
      break;
    case 'g':
      semi = 7;
      break;
    case 'a':
      semi = 9;
      break;
    case 'b':
    case 'h':
      semi = 11;
      break;
    default:
      semi = -1;
      break;
    }

    int oct = defOct;
    bool dotted = false;

    while (*p && *p != ',') {
      if (*p == '#') {
        if (semi >= 0) {
          semi++;
          if (semi > 11) {
            semi = 0;
            oct++;
          }
        }
        p++;
      } else if (*p == '.') {
        dotted = true;
        p++;
      } else if (*p >= '0' && *p <= '9') {
        oct = detail::parseInt(p);
      } else {
        p++;
      }
    }

    int noteMs = wholeNoteMs / dur;
    if (dotted)
      noteMs += noteMs / 2;

    if (semi >= 0) {
      songNotes[totalNotes].semitone = semi;
      songNotes[totalNotes].octave = oct;
      songNotes[totalNotes].durationMs = noteMs;
      totalNotes++;
      totalSongIdealMs += noteMs;
    }
  }

  return totalNotes;
}

static uint32_t getNoteFreq(int semitone, int octave) {
  if (semitone < 0 || semitone > 11)
    return 0;
  return (octave >= 4) ? (BASE_FREQ[semitone] << (octave - 4))
                       : (BASE_FREQ[semitone] >> (4 - octave));
}

static void formatNoteLabel(int semitone, int octave, char *out,
                            size_t outSize) {
  if (semitone < 0 || semitone > 11) {
    snprintf(out, outSize, "---");
    return;
  }
  snprintf(out, outSize, "%s%d", NOTE_NAMES[semitone], octave);
}

extern "C" void app_main(void) {
  initHardware();
  buzzerInit(BUZZER_PIN);

  lcd.setRotated(false);
  lcd.setAsciiOverride('^', GLYPH_CURSOR);
  lcd.setAsciiOverride('@', GLYPH_LOCKED);
  lcd.begin();

  //parseSong(SONG_RTTTL);

  float baselineAdc = 0.0f;
  for (int i = 0; i < 24; ++i) {
    baselineAdc += readLdrAdc();
  }
  baselineAdc /= 24.0f;

  int64_t lastDrumHitUs = 0;
  bool drumRearmed = true;
  int dropConfirmCount = 0;

  GameState state = STATE_MENU;
  int noteIdx = 0;
  float accSum = 0.0f;
  int64_t gameStartUs = 0;
  int64_t finalDurationMs = 0;
  int64_t feedbackUntilUs = 0;
  const char *feedbackText = nullptr;

  int64_t toneOffUs = 0;
  int64_t victoryStartUs = 0;

  float smoothedDist = 18.0f;
  int playerSemi = -1;
  int64_t lastPingUs = 0;

  char row0[64];
  char row1[64];

  while (true) {
    int64_t now = esp_timer_get_time();

    float curAdc = readLdrAdc();
    float drop = baselineAdc - curAdc;
    bool hit = false;

    if (drumRearmed) {
      if (drop >= DRUM_DROP_THRESHOLD &&
          (now - lastDrumHitUs) >= DRUM_COOLDOWN_US) {
        dropConfirmCount++;
        if (dropConfirmCount >= 2) {
          hit = true;
          lastDrumHitUs = now;
          drumRearmed = false;
          dropConfirmCount = 0;
        }
      } else {
        dropConfirmCount = 0;
        if (drop < (DRUM_DROP_THRESHOLD * 0.25f)) {
          baselineAdc = baselineAdc * 0.99f + curAdc * 0.01f;
        }
      }
    } else {
      if (drop < (DRUM_DROP_THRESHOLD * 0.35f)) {
        drumRearmed = true;
      } else if ((now - lastDrumHitUs) > 850000) {
        drumRearmed = true;
        baselineAdc = curAdc;
      }
    }

    if ((now - lastPingUs) >= 40000) {
      lastPingUs = now;
      triggerUltrasonic();
    }

    int64_t dur = echoDurationUs;
    bool echoFresh = (lastEchoUs > 0) && ((now - lastEchoUs) < 300000);
    float d =
        (echoFresh && dur > 0) ? ((dur * 0.0343f) * 0.5f) : -1.0f; // gemini
    bool handDetected = echoFresh && (d > 0.5f) && (d <= DIST_DETECT_CM);

    if (handDetected) {
      float clamped = d;
      if (clamped < DIST_MIN_CM)
        clamped = DIST_MIN_CM;
      if (clamped > DIST_MAX_CM)
        clamped = DIST_MAX_CM;
      smoothedDist = smoothedDist * 0.6f + clamped * 0.4f; // gemini

      float norm = (smoothedDist - DIST_MIN_CM) / (DIST_MAX_CM - DIST_MIN_CM);
      int mapped = (int)(norm * 11.99f); // gemini, note mapping, yuck
      if (mapped < 0)
        mapped = 0;
      if (mapped > 11)
        mapped = 11;
      playerSemi = mapped;
    } else {
      playerSemi = -1;
    }

    if (toneOffUs > 0 && now >= toneOffUs) {
      detail::setTone(0);
      toneOffUs = 0;
    }

    if(state == STATE_MENU){
        
        int selection = playerSemi / 2;
        if(selection < 0 && selection >= 7)
            selection = 0;

        snprintf(row0, sizeof(row0), "%d %s", selection, SONGS[selection]);
        snprintf(row1, sizeof(row1), "  -BONGO GAME-   ");
        lcd.printAt(0, 0, row0);
        lcd.printAt(1, 0, row1);
        ESP_LOGI("BONGO-MENU", "%d selection", selection);

        if(hit){
            SONG_RTTTL = SONGS[selection];
            parseSong(SONG_RTTTL);
            state = STATE_PLAYING;
        }
        

    }
    else if (state == STATE_PLAYING) {
      SongNote target = songNotes[noteIdx];

      if (hit) {
        if (noteIdx == 0) {
          gameStartUs = now;
        }

        int err =
            (playerSemi < 0) ? 12 : std::abs(playerSemi - target.semitone);
        float noteScore = 0.0f;
        if (err == 0) {
          noteScore = 100.0f;
          feedbackText = "PERFECT";
        } else if (err == 1) {
          noteScore = 60.0f;
          feedbackText = "APROAPE";
        } else if (err == 2) {
          noteScore = 25.0f;
          feedbackText = "SLAB   ";
        } else {
          noteScore = 0.0f;
          feedbackText = "LASA-TE ";
        }

        accSum += noteScore;
        feedbackUntilUs = now + 260000;

        if (playerSemi >= 0) {
          detail::setTone(getNoteFreq(playerSemi, target.octave));
          toneOffUs = now + NOTE_RING_US;
        } else {
          detail::setTone(130);
          toneOffUs = now + 180000;
        }

        noteIdx++;
        if (noteIdx >= totalNotes) {
          finalDurationMs = (now - gameStartUs) / 1000;
          if (finalDurationMs <= 0)
            finalDurationMs = 1;
          state = STATE_FINISHED;
          victoryStartUs = (toneOffUs > now) ? toneOffUs : now;
        }
      }
      if (state == STATE_PLAYING) {
        SongNote curTarget = songNotes[noteIdx];
        char curLabel[16];
        formatNoteLabel(curTarget.semitone, curTarget.octave, curLabel,
                        sizeof(curLabel));

        char track[13];
        for (int s = 0; s < 12; ++s) {
          if (s == curTarget.semitone && s == playerSemi) {
            track[s] = '@';
          } else if (s == curTarget.semitone) {
            track[s] = '*';
          } else if (s == playerSemi) {
            track[s] = '^';
          } else {
            track[s] = '-';
          }
        }
        track[12] = '\0';

        snprintf(row0, sizeof(row0), "%-3s %s", curLabel, track);

        char nextLabel[16];
        if (noteIdx + 1 < totalNotes) {
          formatNoteLabel(songNotes[noteIdx + 1].semitone,
                          songNotes[noteIdx + 1].octave, nextLabel,
                          sizeof(nextLabel));
        } else {
          snprintf(nextLabel, sizeof(nextLabel), "FIN");
        }

        if (now < feedbackUntilUs && feedbackText != nullptr) {
          snprintf(row1, sizeof(row1), "URM:%-3s  %s", nextLabel, feedbackText);
        } else if (playerSemi >= 0) {
          char tuLabel[16];
          formatNoteLabel(playerSemi, curTarget.octave, tuLabel,
                          sizeof(tuLabel));
          snprintf(row1, sizeof(row1), "URM:%-3s  TU:%-4s", nextLabel, tuLabel);
        } else if (echoFresh && d > 0.0f) {
          int cm = (int)(d + 0.5f);
          if (cm > 999)
            cm = 999;
          snprintf(row1, sizeof(row1), "URM:%-3s TU:%3dcm", nextLabel, cm);
        } else {
          snprintf(row1, sizeof(row1), "URM:%-3s TU:NO_EC", nextLabel);
        }

        lcd.printAt(0, 0, row0);
        lcd.printAt(1, 0, row1);
      }
    } else if(state == STATE_FINISHED) {
      if (victoryStartUs > 0 && now >= victoryStartUs) {
        victoryStartUs = 0;
        playThisSong(VICTORY_RTTTL, false);
      }

      int accPct = (totalNotes > 0) ? (int)(accSum / totalNotes + 0.5f) : 0;
      if (accPct > 100)
        accPct = 100;

      float refTimeMs = totalSongIdealMs * 2.0f;
      int spdPct = 100;
      if (finalDurationMs > refTimeMs) {
        float ratio = refTimeMs / (float)finalDurationMs;
        spdPct = (int)(ratio * 100.0f + 0.5f);
      }
      if (spdPct < 0)
        spdPct = 0;
      if (spdPct > 100)
        spdPct = 100;

      static bool needsPrintingInitialResults = true;

      if(needsPrintingInitialResults){
        snprintf(row0, sizeof(row0), "ACURATETE: %3d%% ", accPct);
        snprintf(row1, sizeof(row1), "VITEZA:    %3d%% ", spdPct);

        lcd.printAt(0, 0, row0);
        lcd.printAt(1, 0, row1);
      }

      if (hit) { // game reset da e enervant mai tbie o conditie
        if (playerSemi == 0) {
          victoryStartUs = 0;
          toneOffUs = 0;
          detail::setTone(0);
          stopSong();
          noteIdx = 0;
          accSum = 0.0f;
          feedbackText = nullptr;
          state = STATE_MENU;
          needsPrintingInitialResults = true;
        } else {
          needsPrintingInitialResults = false;
          snprintf(row0, sizeof(row0), "AC:%3d%% VIT:%3d%% ", accPct, spdPct);
          snprintf(row1, sizeof(row1), "Replay: %d = 0      ", playerSemi);

          lcd.printAt(0, 0, row0);
          lcd.printAt(1, 0, row1);
        }
        ESP_LOGI("BONGO_DEBUG", "HIT! @ endgame btw %d", playerSemi);
      }
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}