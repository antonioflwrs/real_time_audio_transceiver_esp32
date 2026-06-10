extern i2c_dev_t *es8388_dev;

esp_err_t init_control(main_config *config, i2c_dev_t *es8388_dev_in);

void ramp_to(i2c_dev_t *dev, float vol);

