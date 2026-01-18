/*-------------------------------------------------*/
/*                                                 */
/*            	   中断服务函数          	   	   */
/*                                                 */
/*-------------------------------------------------*/

#include "stm32f10x.h"     //包含需要的头文件
#include "stm32f10x_it.h"  //包含需要的头文件
#include "usart.h"        //包含需要的头文件
#include "usart2.h"        //包含需要的头文件
#include "timer3.h"        //包含需要的头文件
#include "mqtt.h"          //包含需要的头文件                  
#include "BQ76930.h"
#include "gps.h"
#include "led.h"
#include "can.h"
/*-------------------------------------------------*/
/*函数名：串口2接收中断函数（最高优先级，处理接收数据）*/
/*参  数：无                                       */
/*返回值：无                                       */
/*-------------------------------------------------*/
void USART2_IRQHandler(void)   
{                      
	if(USART_GetITStatus(USART2, USART_IT_RXNE) != RESET)    //如果USART_IT_RXNE标志置位，表示有数据到了，进入if分支
	{  
		if(connectFlag == 0) 							     //如果connectFlag等于0，当前还没有连接服务器，处于指令配置状态
		{                                     
			if(USART2->DR)
			{                                     			 //处于指令配置状态时，非零值才保存到缓冲区	
				Usart2_RxBuff[Usart2_RxCounter] = USART2->DR;//保存到缓冲区	
				Usart2_RxCounter++; 						 //每接收1个字节的数据，Usart2_RxCounter加1，表示接收的数据总量+1 
			}					
		}
		else
		{		                                           	 //反之connectFlag等于1，连接上服务器了	
			Usart2_RxBuff[Usart2_RxCounter] = USART2->DR;    //把接收到的数据保存到Usart2_RxBuff中				
			if(Usart2_RxCounter == 0)
			{    									    											 //如果Usart2_RxCounter等于0，表示是接收的第1个数据，进入if分支				
				TIM_Cmd(TIM4, ENABLE); 
			}
			else																						 //else分支，表示果Usart2_RxCounter不等于0，不是接收的第一个数据
			{                        									    
				TIM_SetCounter(TIM4, 0);  
			}	
			Usart2_RxCounter++;         				     //每接收1个字节的数据，Usart2_RxCounter加1，表示接收的数据总量+1 
		}
	}
} 
/*-------------------------------------------------*/
/*函数名：定时器4中断服务函数。处理MQTT数据          */
/*参  数：无                                       */
/*返回值：无                                       */
/*-------------------------------------------------*/
void TIM4_IRQHandler(void)
{
	if(TIM_GetITStatus(TIM4, TIM_IT_Update) != RESET)//如果TIM_IT_Update置位，表示TIM4溢出中断，进入if	
	{                	
		memcpy(&MQTT_RxDataInPtr[2], Usart2_RxBuff, Usart2_RxCounter);  //拷贝数据到接收缓冲区
		MQTT_RxDataInPtr[0] = Usart2_RxCounter/256;                  	//记录数据长度高字节
		MQTT_RxDataInPtr[1] = Usart2_RxCounter%256;					 	//记录数据长度低字节
		MQTT_RxDataInPtr += RBUFF_UNIT;                                	//指针下移
		if(MQTT_RxDataInPtr == MQTT_RxDataEndPtr)                     	//如果指针到缓冲区尾部了
			MQTT_RxDataInPtr = MQTT_RxDataBuf[0];                    	//指针归位到缓冲区开头
		Usart2_RxCounter = 0;                                        	//串口2接收数据量变量清零
		TIM_SetCounter(TIM3, 0);                                     	//清零定时器3计数器，重新计时ping包发送时间
		TIM_Cmd(TIM4, DISABLE);                        				 	//关闭TIM4定时器
		TIM_SetCounter(TIM4, 0);                        			 	//清零定时器4计数器
		TIM_ClearITPendingBit(TIM4, TIM_IT_Update);     			 	//清除TIM4溢出中断标志 	
	}
}
/*-------------------------------------------------*/
/*函数名：定时器3中断服务函数 ，发送心跳包（ping，用于保持和服务器连接，长时间没给服务器发送数据会被踢下线），2s和30s两种模式 */
/*参  数：无                                       */
/*返回值：无                                       */
/*-------------------------------------------------*/
void TIM3_IRQHandler(void)
{
	if(TIM_GetITStatus(TIM3, TIM_IT_Update) != RESET)//如果TIM_IT_Update置位，表示TIM3溢出中断，进入if	
		{  
		switch(pingFlag) 					//判断pingFlag的状态
		{                               
			case 0:							//如果pingFlag等于0，表示正常状态，发送Ping报文  
					MQTT_PingREQ(); 		//添加Ping报文到发送缓冲区  
					break;
			case 1:							//如果pingFlag等于1，说明上一次发送到的ping报文，没有收到服务器回复，所以1没有被清除为0，可能是连接异常，我们要启动快速ping模式
					TIM3_ENABLE_2S(); 	    //我们将定时器6设置为2s定时,快速发送Ping报文
					MQTT_PingREQ();			//添加Ping报文到发送缓冲区  
					break;
			case 2:							//如果pingFlag等于2，说明还没有收到服务器回复
			case 3:				            //如果pingFlag等于3，说明还没有收到服务器回复
			case 4:				            //如果pingFlag等于4，说明还没有收到服务器回复	
					MQTT_PingREQ();  		//添加Ping报文到发送缓冲区 
					break;
			case 5:							//如果pingFlag等于5，说明我们发送了多次ping，均无回复，应该是连接有问题，我们重启连接
					connectFlag = 0;        //连接状态置0，表示断开，没连上服务器
					TIM_Cmd(TIM3, DISABLE); //关TIM3 				
					break;			
		}
		pingFlag++;           		   		//pingFlag自增1，表示又发送了一次ping，期待服务器的回复
		TIM_ClearITPendingBit(TIM3, TIM_IT_Update); //清除TIM3溢出中断标志 	
	}
}

/*-------------------------------------------------*/
/*函数名：定时器2中断服务函数，发送温湿度数据，10S */
/*参  数：无                                       */
/*返回值：无                                       */
/*-------------------------------------------------*/
void TIM2_IRQHandler(void)
{
	int VBat1=Batteryval[0];				//定义一个变量，保存湿度值
	int VBat2=Batteryval[1];
	int VBat3=Batteryval[2];
	int VBat4=Batteryval[3];
	int VBat5=Batteryval[4];
	int VBat6=Batteryval[5];
	int VBat7=Batteryval[6];
	int VBat8=Batteryval[7];
	int VBat9=Batteryval[8];
	int VBat10=Batteryval[9];
	int VBat_All=Batteryval[10];
	int Current=Batteryval[11];
	int SOC=Batteryval[32];
	int temperature=Tempval_2;			//定义一个变量，保存温度值	
	int DSG_State=shang[29];
	int CHG_State=shang[30];
	extern int Fan_State;
	extern nmea_msg gpsx; 											//GPS信息
	int tp_E=gpsx.longitude;//GPS经度位置	
	int tp_N=gpsx.latitude;//GPS纬度位置	
	
	extern int OV_VALUE;//mV,过压阈值（禁止充电阈值）
	extern int OV_RCV_VALUE;//mV,过压恢复阈值（允许充电阈值）
	extern int UV_VALUE;//mV,欠压阈值（禁止放电阈值）
	extern int UV_RCV_VALUE;//mV,欠压恢复阈值（允许放电阈值）
	extern int OC_VALUE;//mA,过流阈值（禁止充放电阈值）
	extern int OT_VALUE;//过温阈值
	extern int BL_VALUE;//均衡压差阈值
	extern int OV,UV,OC,OT;//超阈值标志
	extern int FAN_ON_VALUE;//风扇开启阈值
	
	char head1[3];
	char temp[300];				//定义一个临时缓冲区1,不包括报头
	char tempAll[350];			//定义一个临时缓冲区2，包括所有数据
	static char UP_cnt=0;//
	
	int	dataLen = 0;			//报文长度
	LED0=!LED0;
	if(TIM_GetITStatus(TIM2, TIM_IT_Update) != RESET)	
	{ 
		UP_cnt++;
		if(UP_cnt==1)
		{
		//报文1构建与上传
		memset(temp,    0, 300);				    //清空缓冲区1
		memset(tempAll, 0, 350);				//清空缓冲区2
		memset(head1,   0, 3);					//清空MQTT头

		sprintf(temp,"{\"VBat1\":\"%dmV\",\"VBat2\":\"%dmV\",\"VBat3\":\"%dmV\",\"VBat4\":\"%dmV\",\"VBat5\":\"%dmV\",\"VBat6\":\"%dmV\",\"VBat7\":\"%dmV\",\"VBat8\":\"%dmV\",\"VBat9\":\"%dmV\",\"VBat10\":\"%dmV\",\"VBat_All\":\"%dmV\"}",
			VBat1,VBat2,VBat3,VBat4,VBat5,VBat6,VBat7,VBat8,VBat9,VBat10,VBat_All);//构建报文

		head1[0] = 0x03; 						//固定报头
		head1[1] = 0x00; 						//固定报头
		head1[2] = strlen(temp);  				//剩余长度	
		sprintf(tempAll, "%c%c%c%s", head1[0], head1[1], head1[2], temp);
		
		//printf("\r\n"); //串口显示相关数据
		//printf("%s\r\n", tempAll + 3);
		
		dataLen = strlen(temp) + 3;
		MQTT_PublishQs0(Data_TOPIC_NAME,tempAll, dataLen);//添加数据，发布给服务器
		}
		if(UP_cnt==2)
		{
		//报文2构建与上传
		
		memset(temp,    0, 300);				    //清空缓冲区1
		memset(tempAll, 0, 350);				//清空缓冲区2
		memset(head1,   0, 3);					//清空MQTT头
		tp_E/=100000;
		tp_N/=100000;
		sprintf(temp,"{\"Current\":\"%dmA\",\"SOC\":\"%d%%\",\"temperature\":\"%d\",\"DSG_State\":\"%d\",\"CHG_State\":\"%d\",\"Fan_State\":\"%d\"}",
			Current,SOC,temperature,DSG_State,CHG_State,Fan_State);//构建报文
		head1[0] = 0x03; 						//固定报头
		head1[1] = 0x00; 						//固定报头
		head1[2] = strlen(temp);  				//剩余长度	
		sprintf(tempAll, "%c%c%c%s", head1[0], head1[1], head1[2], temp);
		
		//printf("\r\n"); //串口显示相关数据
		//printf("%s\r\n", tempAll + 3);
		
		dataLen = strlen(temp) + 3;
		MQTT_PublishQs0(Data_TOPIC_NAME,tempAll, dataLen);//添加数据，发布给服务器
		}
		if(UP_cnt==3)
		{
		//报文3构建与上传
		memset(temp,    0, 300);				    //清空缓冲区1
		memset(tempAll, 0, 350);				//清空缓冲区2
		memset(head1,   0, 3);					//清空MQTT头

		sprintf(temp,"{\"OV_VALUE\":\"%dmV\",\"OV_RCV_VALUE\":\"%dmV\",\"UV_VALUE\":\"%dmV\",\"UV_RCV_VALUE\":\"%dmV\",\"OC_VALUE\":\"%dmA\",\"OT_VALUE\":\"%d\",\"BL_VALUE\":\"%dmV\"}",
			OV_VALUE,OV_RCV_VALUE,UV_VALUE,UV_RCV_VALUE,OC_VALUE,OT_VALUE,BL_VALUE);//构建报文
			
		head1[0] = 0x03; 						//固定报头
		head1[1] = 0x00; 						//固定报头
		head1[2] = strlen(temp);  				//剩余长度	
		sprintf(tempAll, "%c%c%c%s", head1[0], head1[1], head1[2], temp);
		
		//printf("\r\n"); //串口显示相关数据
		//printf("%s\r\n", tempAll + 3);
		
		dataLen = strlen(temp) + 3;
		MQTT_PublishQs0(Data_TOPIC_NAME,tempAll, dataLen);//添加数据，发布给服务器
		}
		if(UP_cnt==4)
		{
			//报文4构建与上传
			memset(temp,    0, 300);				    //清空缓冲区1
			memset(tempAll, 0, 350);				//清空缓冲区2
			memset(head1,   0, 3);					//清空MQTT头

			sprintf(temp,"{\"FAN_ON_VALUE\":\"%d\",\"BL_State\":\"%d\",\"tp_E\":\"%d\",\"tp_N\":\"%d\",\"OV\":\"%d\",\"UV\":\"%d\",\"OC\":\"%d\",\"OT\":\"%d\"}",
				FAN_ON_VALUE,BL_State,tp_E,tp_N,OV,UV,OC,OT);//构建报文


			head1[0] = 0x03; 						//固定报头
			head1[1] = 0x00; 						//固定报头
			head1[2] = strlen(temp);  				//剩余长度	
			sprintf(tempAll, "%c%c%c%s", head1[0], head1[1], head1[2], temp);
			
			//printf("\r\n"); //串口显示相关数据
			//printf("%s\r\n", tempAll + 3);
			
			dataLen = strlen(temp) + 3;
			MQTT_PublishQs0(Data_TOPIC_NAME,tempAll, dataLen);//添加数据，发布给服务器
		
			CAN_Update_val_flag=1;//CAN上传
			UP_cnt=0;//循环选择发送标志归零
		}
		
		TIM_ClearITPendingBit(TIM2, TIM_IT_Update);   	
	}
}

/*-------------------------------------------------*/
/*函数名：不可屏蔽中断处理函数                     */
/*参  数：无                                       */
/*返回值：无                                       */
/*-------------------------------------------------*/
void NMI_Handler(void)
{

}

/*-------------------------------------------------*/
/*函数名：硬件出错后进入的中断处理函数             */
/*参  数：无                                       */
/*返回值：无                                       */
/*-------------------------------------------------*/
void HardFault_Handler(void)
{

}

/*-------------------------------------------------*/
/*函数名：内存管理中断处理函数                     */
/*参  数：无                                       */
/*返回值：无                                       */
/*-------------------------------------------------*/
void MemManage_Handler(void)
{

}

/*-------------------------------------------------*/
/*函数名：预取指失败，存储器访问失败中断处理函数   */
/*参  数：无                                       */
/*返回值：无                                       */
/*-------------------------------------------------*/
void BusFault_Handler(void)
{

}

/*-------------------------------------------------*/
/*函数名：未定义的指令或非法状态处理函数           */
/*参  数：无                                       */
/*返回值：无                                       */
/*-------------------------------------------------*/
void UsageFault_Handler(void)
{

}

/*-------------------------------------------------*/
/*函数名：软中断，SWI 指令调用的处理函数           */
/*参  数：无                                       */
/*返回值：无                                       */
/*-------------------------------------------------*/
void SVC_Handler(void)
{
	
}

/*-------------------------------------------------*/
/*函数名：调试监控器处理函数                       */
/*参  数：无                                       */
/*返回值：无                                       */
/*-------------------------------------------------*/
void DebugMon_Handler(void)
{
	
}

/*-------------------------------------------------*/
/*函数名：可挂起的系统服务处理函数                 */
/*参  数：无                                       */
/*返回值：无                                       */
/*-------------------------------------------------*/
void PendSV_Handler(void)
{
}

/*-------------------------------------------------*/
/*函数名：SysTic系统嘀嗒定时器处理函数             */
/*参  数：无                                       */
/*返回值：无                                       */
/*-------------------------------------------------*/
u16 nTime;
void SysTick_Handler(void)
{
	if(nTime)
	nTime--;
}
