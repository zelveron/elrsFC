// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <driver/i2c.h>
#include "R1Probe.h"

namespace R1Probe {
// Use the second peripheral only when the original open-drain probe fails.
// The auxiliary task owns the bus. It never waits from inside the FC loop.
struct NativeBus {
    static constexpr i2c_port_t id=I2C_NUM_1;
    bool start(){
        idle();
        if(!digitalRead(dataPin) || !digitalRead(clkPin))return false;
        i2c_config_t cfg={};
        cfg.mode=I2C_MODE_MASTER;
        cfg.sda_io_num=dataPin;cfg.scl_io_num=clkPin;
        cfg.sda_pullup_en=GPIO_PULLUP_ENABLE;cfg.scl_pullup_en=GPIO_PULLUP_ENABLE;
        cfg.master.clk_speed=100000;
        if(i2c_param_config(id,&cfg)!=ESP_OK || i2c_driver_install(id,cfg.mode,0,0,0)!=ESP_OK){
            idle();return false;
        }
        return true;
    }
    void stop(){i2c_driver_delete(id);idle();}
    bool read(uint8_t address,uint8_t reg,uint8_t *data,unsigned size){
        return i2c_master_write_read_device(id,address,&reg,1,data,size,pdMS_TO_TICKS(12))==ESP_OK;
    }
    bool write(uint8_t address,uint8_t reg,uint8_t data){
        uint8_t buf[]={reg,data};
        return i2c_master_write_to_device(id,address,buf,2,pdMS_TO_TICKS(12))==ESP_OK;
    }
};
}
