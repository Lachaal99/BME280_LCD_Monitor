#include"stm32f446xx.h"
#include "timebase.h"
#define TIMEOUT 100 //ms

extern uint8_t address;

static I2C_status_t i2c_wait_sr1_flag(uint32_t flag){

    uint32_t start_ms = timebase_get_ms();

    while(1){
        uint32_t sr1 = I2C1->SR1;

        if(sr1 & I2C_SR1_ARLO) return I2C_STATUS_ARBITRATION_LOSS;
        if(sr1 & I2C_SR1_BERR) return I2C_STATUS_BUS_ERROR;
        if(sr1 & I2C_SR1_OVR)  return I2C_STATUS_OVERRUN;
        if(sr1 &  I2C_SR1_AF)  return I2C_STATUS_NACK; 
        if(sr1 & flag) return I2C_STATUS_OK;
        if(timebase_timeout_expired(start_ms,TIMEOUT)) return I2C_STATUS_TIMEOUT;
    }
}



void i2c_setup(void){
    // clock enabling
    RCC->APB1ENR |= RCC_APB1ENR_I2C1EN; //i2c1 clock
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN; // port b clock enable

    //=========GPIO config PB7 PB6===============
    //moder register AF 
    GPIOB->MODER &= ~(0b11<<(7*2));
    GPIOB->MODER |= 0b10<<(7*2) ;
    GPIOB->MODER &= ~(0b11<<(6*2));
    GPIOB->MODER |= 0b10<<(6*2);
    //otyper open drain 
    GPIOB->OTYPER |= GPIO_OTYPER_OT7 | GPIO_OTYPER_OT6 ;
    //ospeed high speed
    GPIOB->OSPEEDR |= (0b1111 << 12); //7 and 6 at the same time
    //pupdr both pull up
    GPIOB->PUPDR &= ~(GPIO_PUPDR_PUPD7 | GPIO_PUPDR_PUPD6 ); //clear
    GPIOB->PUPDR |= (0x1U <<12 | 0x1U <<14);
    //alternate function config for i2c 
    GPIOB->AFR[0] &= ~(GPIO_AFRL_AFRL6 | GPIO_AFRL_AFRL7); // clear
    GPIOB->AFR[0] |= (GPIO_AFRL_AFRL7_2 | GPIO_AFRL_AFRL6_2); // AF4
    //================== i2c reset ===================
    I2C1->CR1 |= I2C_CR1_SWRST; // put it into reset mode 
    I2C1->CR1 &= ~(I2C_CR1_SWRST);// set it again

    //======================== i2c clock configuration======================
    // disable the peripheral
    I2C1->CR1 &= ~(I2C_CR1_PE);
    // enter the peripheral clock frequency 45MHz
    I2C1->CR2 &= ~(I2C_CR2_FREQ);
    I2C1->CR2 |= 0x2D;
    //ccr register config
    I2C1->CCR =225;
    // TRISE
    I2C1->TRISE= 46;
    // =================== enable the i2c =============
    I2C1->CR1 |= I2C_CR1_PE;
}

//start condition generation
I2C_status_t i2c_start(void){

    uint32_t start_time = timebase_get_ms();
    while (I2C1->CR1 & I2C_CR1_STOP){
        if(timebase_timeout_expired(start_time, TIMEOUT)) return I2C_STATUS_TIMEOUT;
    }

    I2C1->CR1 |= I2C_CR1_START;
    
    return i2c_wait_sr1_flag(I2C_SR1_SB);
}

// stop condition generation
void i2c_stop(void){
    I2C1->CR1 |= I2C_CR1_STOP;
}


// function for the address send handling
I2C_status_t i2c_send_addr(uint8_t adr){
    I2C1->DR = (adr);
    I2C_status_t status = i2c_wait_sr1_flag(I2C_SR1_ADDR); 
    if( status == I2C_STATUS_NACK){
        //abort master connection
        I2C1->CR1 |= I2C_CR1_STOP;
        // clear the AF flag
        I2C1->SR1 = (uint32_t)(~I2C_SR1_AF);
        return status;
    }
    if( status != I2C_STATUS_OK) return status; 
    (void)I2C1->SR1;
    (void)I2C1->SR2;
    return I2C_STATUS_OK;
}



void i2c_send_byte(uint8_t byte){
    I2C1->DR = byte;
    while(!(I2C1->SR1 & I2C_SR1_BTF));
}

void i2c_write_byte_to_reg(uint8_t regadr,uint8_t byte){
    i2c_start();
    i2c_send_addr(address << 1);
    i2c_send_byte(regadr);
    i2c_send_byte(byte);
    i2c_stop();
}



void i2c_read_bytes(uint8_t* buffer , uint8_t size){

    //set the acknowledgement bit
    I2C1->CR1 |= I2C_CR1_ACK;
    uint8_t i=0;
    i2c_start();
    //send the address with read bit
    i2c_send_addr(address<<1 | 0x01);
    
    
    while(size - i> 3){
        while(!(I2C1->SR1 & I2C_SR1_RXNE));
        buffer[i++] = I2C1->DR;
    }
    while(!(I2C1->SR1 & I2C_SR1_BTF));
    // turn off the ack
    I2C1->CR1 &= ~(I2C_CR1_ACK);
    buffer[i++] = I2C1->DR;
    while(!(I2C1->SR1 & I2C_SR1_BTF));
    i2c_stop();

    // Read byte N-1
    buffer[i++] = I2C1->DR;
    while (!(I2C1->SR1 & I2C_SR1_RXNE));
    // Read byte N
    buffer[i++] = I2C1->DR;;

}

uint8_t i2c_read_byte(void){
    // enable the ack
    I2C1->CR1 |= I2C_CR1_ACK;
    i2c_start();
    I2C1->DR = (address << 1 |0x01);
    while(!(I2C1->SR1 & I2C_SR1_ADDR));
    //disable the ACK
    I2C1->CR1 &= ~(I2C_CR1_ACK);
    //clear the ADDR flag
    (void)I2C1->SR1;
    (void)I2C1->SR2;
    //stop generation
    i2c_stop();
    //reading
    while(!(I2C1->SR1 &I2C_SR1_RXNE));
    uint8_t data = I2C1->DR;
    return data;
}