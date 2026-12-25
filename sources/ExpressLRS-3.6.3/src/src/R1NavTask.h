// SPDX-License-Identifier: GPL-3.0-only
// Read-only M80Q UART on J9. External compass uses the spare J12 display pair.
// Never attach the display while using this firmware.
struct NavData {Position pos;Compass compass;uint8_t chip=0;uint32_t bytes=0;bool serial=false,bus=false;};
QueueHandle_t navigation=nullptr;
struct CompassIO {
bool read(uint8_t addr,uint8_t reg,uint8_t *out,unsigned n){
    return i2c_master_write_read_device(I2C_NUM_0,addr,&reg,1,out,n,pdMS_TO_TICKS(5))==ESP_OK;
}
bool write(uint8_t addr,uint8_t reg,uint8_t val){
    uint8_t d[]={reg,val};
    return i2c_master_write_to_device(I2C_NUM_0,addr,d,2,pdMS_TO_TICKS(5))==ESP_OK;
}
};
void navWorker(void*){
    NavData d;Receiver gps;
    uart_config_t u={};u.baud_rate=38400;u.data_bits=UART_DATA_8_BITS;u.parity=UART_PARITY_DISABLE;
    u.stop_bits=UART_STOP_BITS_1;u.flow_ctrl=UART_HW_FLOWCTRL_DISABLE;u.source_clk=UART_SCLK_APB;
    d.serial=!uart_is_driver_installed(UART_NUM_2) && uart_param_config(UART_NUM_2,&u)==ESP_OK &&
        uart_set_pin(UART_NUM_2,UART_PIN_NO_CHANGE,44,UART_PIN_NO_CHANGE,UART_PIN_NO_CHANGE)==ESP_OK &&
        uart_driver_install(UART_NUM_2,1536,0,0,nullptr,0)==ESP_OK;
    gpio_pullup_en(GPIO_NUM_44);
    i2c_config_t b={};b.mode=I2C_MODE_MASTER;b.sda_io_num=41;b.scl_io_num=42;b.master.clk_speed=100000;
    b.sda_pullup_en=GPIO_PULLUP_ENABLE;b.scl_pullup_en=GPIO_PULLUP_ENABLE;
    d.bus=i2c_param_config(I2C_NUM_0,&b)==ESP_OK&&i2c_driver_install(I2C_NUM_0,b.mode,0,0,0)==ESP_OK;
    ExternalMag mag;CompassIO io;
    for(;;){
        vTaskDelay(pdMS_TO_TICKS(10));
        uint32_t now=millis();
        if(d.serial){
            uint8_t data[192];int n=uart_read_bytes(UART_NUM_2,data,sizeof(data),0);
            if(n>0)d.bytes+=n;
            for(int i=0;i<n;i++)gps.push(data[i],now);
            d.pos=gps.fix;
        }
        if(d.bus)mag.poll(io,d.compass,now);
        d.chip=mag.address;
        xQueueOverwrite(navigation,&d);
    }
}
bool navJson(char *buf,size_t cap,const Snapshot &s){
    NavData d;
    if(navigation)xQueuePeek(navigation,&d,0);
    auto &p=d.pos;auto &q=d.compass;uint32_t now=millis();
    float h=(s.forward && !strcmp(s.imu,"OK"))?q.heading(fc.tune,s.pose,now):-1;
    char m[64]="null";
    if(q.ready && now-q.stamp<350)snprintf(m,sizeof(m),"[%d,%d,%d,%.1f,%u]",q.raw[0],q.raw[1],q.raw[2],h,unsigned(d.chip));
    int n=snprintf(buf,cap,",\"gps\":[%d,%ld,%ld,%.2f,%.2f,%.2f,%u,%.2f,%.2f,%u,%u,%u,%u,%u,%u,%d,%d],\"qmc\":%s}\n",
      int(p.fresh(now)),(long)p.lat,(long)p.lon,p.alt,p.speed,p.course,unsigned(p.sats),p.hdop,p.accuracy,
      unsigned(p.utc),unsigned(p.source),unsigned(p.stamp?now-p.stamp:0),unsigned(p.good),unsigned(p.bad),unsigned(d.bytes),int(d.serial),int(d.bus),m);
    return n>0&&size_t(n)<cap;
}
