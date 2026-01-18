/********************************************
 * 硬件连接: D1->PC13;D2->PB0;D3->PB1
 * 调试方式：J-Link-OB
**********************************************************************************/	

//头文件
#include "IO_CTRL.h"

 /**
  * @file   GPIO_Config
  * @brief  IO口引脚配置
  * @param  无
  * @retval 无
  */
void IO_CTRL_Config(void)
{	
    /*BQ76930唤醒引脚*/
    GPIO_InitTypeDef  GPIO_InitStructure;	
    RCC_APB2PeriphClockCmd(GPIOA_RCC| GPIOB_RCC,ENABLE);//使能GPIO的外设时钟
   
    GPIO_InitStructure.GPIO_Pin =MCU_WAKE_BQ;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP; 			 
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA_PORT, &GPIO_InitStructure);
	
		/*风扇引脚*/
		RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO,ENABLE);
    GPIO_PinRemapConfig(GPIO_Remap_SWJ_JTAGDisable,ENABLE);//要先开时钟，再重映射；这句表示关闭jtag，使能swd。
					
		GPIO_InitStructure.GPIO_Pin =  PB15  ;//选择要用的GPIO引脚
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP; //设置引脚模式为推免输出模式						 
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;//设置引脚速度为50MHZ         
    GPIO_Init(GPIOB_PORT, &GPIO_InitStructure);//调用库函数，初始化GPIO
	  PB15_ONOFF(Bit_RESET);
}


