#if FREEINK_DEVICE_WS397
#include "HalVoiceAudio.h"

#include <Logging.h>
#include <Wire.h>

#include "../../include/config.h"
bool IRAM_ATTR HalVoiceAudio::onOverflow(i2s_chan_handle_t, i2s_event_data_t*, void* context) {
  static_cast<HalVoiceAudio*>(context)->overflow.store(true);
  return false;
}
bool HalVoiceAudio::begin(unsigned gain, unsigned volume) {
  overflow = false;
  pinMode(mindos::AUDIO_PA, OUTPUT);
  digitalWrite(mindos::AUDIO_PA, LOW);
  i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  channel.dma_desc_num = 6;
  channel.dma_frame_num = 256;
  if (i2s_new_channel(&channel, nullptr, &rx) != ESP_OK) return false;
  i2s_std_config_t config = {};
  config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(mindos::SAMPLE_RATE);
  config.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
  config.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
  config.gpio_cfg.mclk = static_cast<gpio_num_t>(mindos::AUDIO_MCLK);
  config.gpio_cfg.bclk = static_cast<gpio_num_t>(mindos::AUDIO_BCLK);
  config.gpio_cfg.ws = static_cast<gpio_num_t>(mindos::AUDIO_WS);
  config.gpio_cfg.dout = I2S_GPIO_UNUSED;
  config.gpio_cfg.din = static_cast<gpio_num_t>(mindos::AUDIO_IN);
  i2s_event_callbacks_t events{};
  events.on_recv_q_ovf = onOverflow;
  if (i2s_channel_init_std_mode(rx, &config) != ESP_OK ||
      i2s_channel_register_event_callback(rx, &events, this) != ESP_OK || i2s_channel_enable(rx) != ESP_OK) {
    end();
    return false;
  }
  codec = es8311_create(I2C_NUM_0, ES8311_ADDRESS_0);
  es8311_clock_config_t clock = {false, false, true, mindos::SAMPLE_RATE * 256, mindos::SAMPLE_RATE};
  if (!codec || es8311_init(codec, &clock, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK ||
      es8311_microphone_config(codec, false) != ESP_OK ||
      es8311_microphone_gain_set(codec, static_cast<es8311_mic_gain_t>(gain)) != ESP_OK ||
      es8311_voice_mute(codec, true) != ESP_OK) {
    LOG_ERR("VOICE", "Codec setup failed");
    end();
    return false;
  }
  Wire.beginTransmission(ES8311_ADDRESS_0);
  Wire.write(0x17);  // Vendor es8311_microphone_config: ADC digital volume.
  Wire.write(static_cast<uint8_t>(volume));
  if (Wire.endTransmission() != 0) {
    end();
    return false;
  }
  return true;
}
int HalVoiceAudio::read(void* output, size_t bytes) {
  size_t received = 0;
  if (!rx) return 0;
  const esp_err_t status = i2s_channel_read(rx, output, bytes, &received, 150);
  if (status != ESP_OK && status != ESP_ERR_TIMEOUT) return 0;
  return static_cast<int>(received);
}
void HalVoiceAudio::end() {
  if (rx) {
    i2s_channel_disable(rx);
    i2s_del_channel(rx);
    rx = nullptr;
  }
  if (codec) {
    // Espressif esp_codec_dev es8311_suspend sequence; no shared PMIC rail changes.
    static constexpr uint8_t standby[][2] = {{0x32, 0x00}, {0x17, 0x00}, {0x0e, 0xff}, {0x12, 0x02}, {0x14, 0x00},
                                             {0x0d, 0xfa}, {0x15, 0x00}, {0x02, 0x10}, {0x00, 0x00}, {0x00, 0x1f},
                                             {0x01, 0x30}, {0x01, 0x00}, {0x45, 0x00}, {0x0d, 0xfc}, {0x02, 0x00}};
    for (const auto& setting : standby) {
      Wire.beginTransmission(ES8311_ADDRESS_0);
      Wire.write(setting[0]);
      Wire.write(setting[1]);
      if (Wire.endTransmission() != 0) LOG_ERR("VOICE", "Codec standby I2C failure");
    }
    es8311_delete(codec);
    codec = nullptr;
  }
}

#endif
