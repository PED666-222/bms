#include "led.h"
#include "delay.h"
#include "sys.h"
#include "usart.h" 
#include "24cxx.h"	
#include "can.h"
#include "wdg.h"
#include "BQ76930.h"
#include "i2c1.h"
#include "gps.h"	
#include "usart3.h" 
#include "IO_CTRL.h"
#include "control.h"     //包含需要的头文件
#include "usart2.h"      //包含需要的头文件
#include "timer2.h"      //包含需要的头文件
#include "timer3.h"      //包含需要的头文件
#include "timer4.h"      //包含需要的头文件
#include "wifi.h"	     //包含需要的头文件
#include "mqtt.h"        //包含需要的头文件

#define	BMS_V1
//#define DEBUG
#ifdef DEBUG
#endif //DEBUG
#ifdef BMS_V1
#endif //BMS_V1
/************************************************
 使用ALIENTEK战舰STM32开发板开发程序的注意点：
 1、LED口不一致。需把PA6连接至PB5或PE5.
 2、相比BMS板没有BQ76930芯片，无法在战舰上使用它，但是不影响调试
 3、战舰板相比BMS板多了ATK模块GPS。接口与BMS板一致，无缝兼容（串口3）。
 4、战舰板可以用排线连接ESP8266。接口与BMS板一致，无缝兼容（串口2）。
 5、需要修改芯片名称和C宏定义
 电池管理：
 读取所有单体电池电压Batteryval[0-9]；
 读取电池串电流Batteryval[11]、温度Batteryval[12]；
 据此进行管理；
 另外，读取
 SYSCLK=HCLK=PCLK1=PCLK2=8MHz(HSE)
************************************************/


const u8 TEXT_Buffer[]={"BMS V2,created by Yin Diwei."};//要写入到24c02的字符串数组
u8 mode=CAN_Mode_LoopBack;//CAN工作模式;CAN_Mode_Normal(0)：普通模式，CAN_Mode_LoopBack(1)：环回模式

u8 USART1_TX_BUF[USART3_MAX_RECV_LEN]; 					//串口1发送缓存区,用于GPS数据保存
nmea_msg gpsx; 											//GPS信息
__align(4) u8 dtbuf[50];   								//打印缓存器
const char *fixmode_tbl[4]={"Fail","Fail"," 2D "," 3D "};	//fix mode字符串 
#define SIZE sizeof(TEXT_Buffer)	
unsigned char can_buf[8]={0};

int OV_VALUE=4200;//mV,过压阈值（禁止充电阈值）
int OV_RCV_VALUE=4000;//mV,过压恢复阈值（允许充电阈值）
int UV_VALUE=3700;//mV,欠压阈值（禁止放电阈值）
int UV_RCV_VALUE=3750;//mV,欠压恢复阈值（允许放电阈值）
int OC_VALUE=200;//mA,过流阈值（禁止充放电阈值）
int OT_VALUE=60;//过温阈值
int BL_VALUE=50;//均衡压差阈值
int OV=0,UV=0,OC=0,OT=0;//超阈值标志
int Fan_State=0;//风扇开启标志
int FAN_ON_VALUE=30;//风扇开启阈值
//保存电池组信息
void Save_Bat_24C02()
{
	u8 buf[20]={0};
	AT24CXX_Write(OV_VALUE_ADDR,buf,20);
	AT24CXX_WriteLenByte(OV_VALUE_ADDR,OV_VALUE,2);
	AT24CXX_WriteLenByte(OV_VALUE_ADDR,OV_VALUE,2);
	AT24CXX_WriteLenByte(OV_RCV_VALUE_ADDR,OV_RCV_VALUE,2);
	AT24CXX_WriteLenByte(UV_VALUE_ADDR,UV_VALUE,2);
	AT24CXX_WriteLenByte(UV_RCV_VALUE_ADDR,UV_RCV_VALUE,2);
	//AT24CXX_WriteLenByte(OC_VALUE_ADDR,OC_VALUE,2);
	AT24CXX_WriteLenByte(OT_VALUE_ADDR,OT_VALUE,1);
	AT24CXX_WriteLenByte(BL_VALUE_ADDR,BL_VALUE,1);
	AT24CXX_WriteLenByte(FAN_ON_VALUE_ADDR,FAN_ON_VALUE,1);
}
//读取电池组信息
void Read_Bat_24C02()
{
	OV_VALUE=AT24CXX_ReadLenByte(OV_VALUE_ADDR,2);
	OV_RCV_VALUE=AT24CXX_ReadLenByte(OV_RCV_VALUE_ADDR,2);
	UV_VALUE=AT24CXX_ReadLenByte(UV_VALUE_ADDR,2);
	UV_RCV_VALUE=AT24CXX_ReadLenByte(UV_RCV_VALUE_ADDR,2);
	//OC_VALUE=AT24CXX_ReadLenByte(OC_VALUE_ADDR,2);
	OT_VALUE=AT24CXX_ReadLenByte(OT_VALUE_ADDR,1);
	BL_VALUE=AT24CXX_ReadLenByte(BL_VALUE_ADDR,1);
	FAN_ON_VALUE=AT24CXX_ReadLenByte(FAN_ON_VALUE_ADDR,1);
	printf("OV_VALUE:%d\r\n",OV_VALUE);
	printf("OV_RCV_VALUE:%d\r\n",OV_RCV_VALUE);
	printf("UV_VALUE:%d\r\n",UV_VALUE);
	printf("UV_RCV_VALUE:%d\r\n",UV_RCV_VALUE);
	//printf("OC_VALUE:%d\r\n",OC_VALUE);
	printf("OT_VALUE:%d\r\n",OT_VALUE);
	printf("BL_VALUE:%d\r\n",BL_VALUE);
	printf("FAN_ON_VALUE:%d\r\n",FAN_ON_VALUE);
}
	
//显示GPS定位信息 
void Gps_Msg_Show(void)
{
 	float tp;		   	 
	tp=gpsx.longitude;	  
	printf("Longitude:%.5f %1c ",tp/=100000,gpsx.ewhemi);	//得到经度字符串
	tp=gpsx.latitude;	   
	printf("Latitude:%.5f %1c ",tp/=100000,gpsx.nshemi);	//得到纬度字符串
	tp=gpsx.altitude;	   
 	printf("Altitude:%.1fm ",tp/=10);	    			//得到高度字符串
	tp=gpsx.speed;	   
 	printf("Speed:%.3fkm/h ",tp/=1000);		    		//得到速度字符串	 
	if(gpsx.fixmode<=3)														//定位状态
	{  
		printf("Fix Mode:%s ",fixmode_tbl[gpsx.fixmode]);	
	}	 	   
	printf("GPS+BD Valid satellite:%02d ",gpsx.posslnum);	 		//用于定位的GPS卫星数
	printf("GPS Visible satellite:%02d ",gpsx.svnum%100);	 		//可见GPS卫星数
	printf("BD Visible satellite:%02d ",gpsx.beidou_svnum%100);	 		//可见北斗卫星数
	printf("UTC Date:%04d/%02d/%02d ",gpsx.utc.year,gpsx.utc.month,gpsx.utc.date);	//显示UTC日期
	printf("UTC Time:%02d:%02d:%02d ",gpsx.utc.hour,gpsx.utc.min,gpsx.utc.sec);	//显示UTC时间
}

void Uart1_ReceiveData_Callback()
{
	float tp;
	char BL1,BL2;
	u8 datatemp[SIZE];//读24c02的缓冲区
	u8 i;//for循环累加条件变量
	u8 CAN_Send_flag;//CAN发送成功标志
	u8 CAN_Recv_flag;//CAN接收成功标志
	if(USART_RX_BUF[0]==0x01)//写入24C02
	{
 		AT24CXX_Write(100,(u8*)TEXT_Buffer,SIZE);
		printf("AT24C02写入完成！\r\n");//提示写入完成
	}
	else if(USART_RX_BUF[0]==0x02)//读出24C02
	{
		printf("开始读取AT24C02...\r\n");   
 		AT24CXX_Read(100,datatemp,SIZE);
		printf("读取到的数据是:%s\r\n",datatemp);//显示读到的字符串
		Read_Bat_24C02();
	}
	
	if(USART_RX_BUF[1]==0x01)//通过CAN总线发送一次数据
	{
		for(i=0;i<8;i++)
		{
			can_buf[i]=i;//创建8个数据，放入缓冲数组。
		}
			CAN_Send_flag=Can_Send_Msg(can_buf,8);//把8字节数组通过CAN发送 
		if(CAN_Send_flag)printf("CAN发送失败。\r\n");		//提示发送失败
			else printf("CAN发送成功。\r\n");	 		//提示发送成功								   
	}
	else if(USART_RX_BUF[1]==0x02)//改变CAN的工作模式
	{	   
		mode=!mode;
  	CAN_Mode_Init(CAN_SJW_1tq,CAN_BS2_8tq,CAN_BS1_9tq,4,mode);//CAN模式初始化, 波特率500Kbps 
		if(mode==0)//普通模式，需要2个开发板
		{
			printf("已设置CAN为普通模式。\r\n"); 
		}
		else //回环模式,一个开发板就可以测试了.
		{
 			printf("已设置CAN为回环模式。\r\n");
		}	
	}
	CAN_Recv_flag=Can_Receive_Msg(can_buf);
	if(CAN_Recv_flag)//接收到有数据
	{			
		printf("CAN收到数据:\r\n");
		for(i=0;i<CAN_Recv_flag;i++)
		{									    
			printf("%d ",can_buf[i]);
 		}
		printf("\r\n");//插入换行
	}	
	if(USART_RX_BUF[2]==0x01)//读取数据信息
	{
		printf("电池数据:\r\n");
		Get_Update_Data();	
		printf("DSG_State:%d\r\n",shang[29]);
		printf("CHG_State:%d\r\n",shang[30]);
		printf("BL_State:%d\r\n",BL_State);
		BL1=IIC1_read_one_byte(CELLBAL1);
		BL2=IIC1_read_one_byte(CELLBAL2);		
		printf("BLCELL1:%d,BLCELL2:%d.\r\n",BL1,BL2);
		printf("Fan_State:%d\r\n",Fan_State);
		printf("控制信息:\r\n");
		printf("OV_VALUE:%d\r\n",OV_VALUE);
		printf("OV_RCV_VALUE:%d\r\n",OV_RCV_VALUE);
		printf("UV_VALUE:%d\r\n",UV_VALUE);
		printf("UV_RCV_VALUE:%d\r\n",UV_RCV_VALUE);
		printf("OC_VALUE:%d\r\n",OC_VALUE);
		printf("OT_VALUE:%d\r\n",OT_VALUE);
		printf("BL_VALUE:%d\r\n",BL_VALUE);
		printf("FAN_ON_VALUE:%d\r\n",FAN_ON_VALUE);
		printf("GPS数据:\r\n");
		tp=gpsx.longitude;
		printf("tp_E:%.5f\r\n",tp/100000);
		tp=gpsx.latitude;
		printf("tp_N:%.5f\r\n",tp/100000);
		printf("告警信息:\r\n");
		printf("OV:%d\r\n",OV);
		printf("UV:%d\r\n",UV);
		printf("OC:%d\r\n",OC);
		printf("OT:%d\r\n",OT);
	}
}

int main(void)
{		
 	#ifdef DEBUG
	u16 t=0;  //向串口1发字符串时的循环发送字符计数
	u16 len=0;	//串口1收到的字符串长度
	#endif //DEBUG
	unsigned int Send_cnt=0;//上传云平台计数
	unsigned int Send_cnt2=0;//cnt每当可以整除3（3个报文）时+1.
	uint32_t times=0;//死循环中自加的变量，用于延时
	u8 key=0XFF;//GPS模块的时钟脉冲宽度配置是否成功标志
	u16 rxlen=0;//串口3接收数据长度
	u16 i=0;//串口3接收循环变量
	u8 j=0,j1=0;//GPS初始化报错信息、初始化循环尝试次数
	u8 OC_cnt=0;
	u8 CAN_Recv_flag2;//CAN接收成功标志
	//char DataRxtemp[10];			//定义一个临时缓冲区，处理从云平台接收的数据
	#ifdef BMS_V1
	GPIO_InitTypeDef  GPIO_InitStructure;
	#endif //BMS_V1
	 
	SYSTICK_Init();//延时函数初始化	 
	delay_ms(1000);
	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2); //设置NVIC中断分组2:2位抢占优先级，2位响应优先级
	uart_init(115200);	 //串口初始化为115200
	 
 	IO_CTRL_Config(); //系统的一些IO口设置；
	I2C1_Configuration();  //BQ76930_1的IIC配置；
	BQ76930_config();      //BQ76930的初始化，唤醒设备，OV,UV,SCD,OCD的配置；	
	printf("\r\n/*基于STM32和Onenet云平台的电池远程管理系统*/\r\n");
	LED_Init();			     //LED端口初始化
	#ifdef BMS_V1
 	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);	
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_12|GPIO_Pin_13;				
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP; 		 
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;		 //IO口速度为50MHz
	GPIO_Init(GPIOB, &GPIO_InitStructure);					 
	PBout(12)=PBout(13)=1;//使能CAN收发芯片、24C02
	#endif //BMS_V1
	Usart2_Init(115200);   //串口2功能初始化，波特率115200		
	TIM4_Init(56,7200);   //TIM4初始化，定时时间 56*7200*1000/8000000 = 50ms
	
	AT24CXX_Init();			//IIC初始化 
	while(AT24CXX_Check())//检测不到24c02
	{
		printf("/*AT24C02初始化失败，重试中...*/\r\n");
		delay_ms(500);
	}
	
	CAN_Mode_Init(CAN_SJW_1tq,CAN_BS2_8tq,CAN_BS1_9tq,4,CAN_Mode_LoopBack);//CAN初始化环回模式,波特率500Kbps    
	
	WiFi_ResetIO_Init();   //初始化WiFi的复位IO
	IoT_Parameter_Init();  //初始化云IoT平台MQTT服务器的参数	
	if(connectFlag == 0)	
	{ 
			printf("需要连接服务器\r\n");               //串口输出信息
			TIM_Cmd(TIM4, DISABLE);                        //关闭TIM4 
			TIM_Cmd(TIM3, DISABLE);                        //关闭TIM3  
			WiFi_RxCounter = 0;                            //WiFi接收数据量变量清零                        
			memset(WiFi_RX_BUF, 0, WiFi_RXBUFF_SIZE);      //清空WiFi接收缓冲区 
			if(WiFi_Connect_IoTServer() == 0)			   //如果WiFi连接云服务器函数返回0，表示正确，进入if
			{   			     
				printf("建立TCP连接成功\r\n");          //串口输出信息
				connectFlag = 1;                           //connectFlag置1，表示连接成功	
				WiFi_RxCounter = 0;                        //WiFi接收数据量变量清零                        
				memset(WiFi_RX_BUF, 0, WiFi_RXBUFF_SIZE);  //清空WiFi接收缓冲区 
				MQTT_Buff_Init();                          //初始化发送缓冲区                    
			}				
	}	

	usart3_init(38400);		//初始化串口3 
	j=SkyTra_Cfg_Rate(5);
	if(j!=0)	//设置定位信息更新速度为5Hz,顺便判断GPS模块是否在位. 
	{
		do
		{
			delay_ms(50);
			j1++;
			printf("/*GPS初始化信息码:%d.*/\r\n",j);
			usart3_init(9600);			//初始化串口3波特率为9600
	  	SkyTra_Cfg_Prt(3);			//重新设置模块的波特率为38400
			usart3_init(38400);			//初始化串口3波特率为38400
      key=SkyTra_Cfg_Tp(100000);	//脉冲宽度为100ms
			if(j1>=2)//重试一次，再不行就放弃
			{
				printf("/*GPS模块初始化失败，请排查硬件*/\r\n");
				break;
			}
		}while(SkyTra_Cfg_Rate(5)!=0&&key!=0);//配置SkyTraF8-BD的更新速率为5Hz
		delay_ms(500);
	}
	//IWDG_Init(4,625);    //与分频数为64,重载值为625,溢出时间为1s
 	
	printf("/*初始化完毕*/\r\n");
	printf("/*请发送以回车换行结尾的命令，例如：0200010d0a(Hex)*/\r\n"); 
	printf("/*控制字节1:01 写AT24C02（作者和版本信息）;02 读AT24C02（作者和版本信息）*/\r\n");
	printf("/*控制字节2:01 试发CAN报文;02 切换CAN控制器模式，默认回环模式（自发自收），可切普通模式*/\r\n");
	printf("/*控制字节3:01 读取所有系统状态信息*/\r\n"); 
	printf("/*当前电池管理参数：\r\n"); 	
	Read_Bat_24C02();//读出EEPROM的电池数据
	printf("*/\r\n");
 	while(1)
	{
		//IWDG_Feed();//喂狗
		if(USART_RX_STA&0x8000)
		{					   
			#ifdef DEBUG
			len=USART_RX_STA&0x3fff;//得到此次接收到的数据长度
			printf("\r\nYour message is:\r\n\r\n");
			for(t=0;t<len;t++)
			{
				USART_SendData(USART1, USART_RX_BUF[t]);//向串口1发送数据
				while(USART_GetFlagStatus(USART1,USART_FLAG_TC)!=SET);//等待发送结束
			}
			printf("\r\n\r\n");//插入换行
			#endif //DEBUG
			Uart1_ReceiveData_Callback();
			USART_RX_STA=0;
		}
		else
		{
			times++;
			if(times%1000000==0)printf("/*请发送以回车换行结尾的命令...*/\r\n");  
			//if(times%30==0)LED0=!LED0;//闪烁LED,提示系统正在运行.
			//delay_ms(10);   
		}
		if(USART3_RX_STA&0X8000)		//接收到一次GPS数据了
		{
			rxlen=USART3_RX_STA&0X7FFF;	//得到数据长度
			for(i=0;i<rxlen;i++)USART1_TX_BUF[i]=USART3_RX_BUF[i];	   
 			USART3_RX_STA=0;		   	//启动下一次接收
			USART1_TX_BUF[i]=0;			//自动添加结束符
			GPS_Analysis(&gpsx,(u8*)USART1_TX_BUF);//分析字符串
 		}
		if(CAN_Update_val_flag==1)
		{
			CAN_Update_val_flag=0;
			can_buf[0]=OV;
			can_buf[1]=UV;
			can_buf[2]=OC;
			can_buf[3]=OT;
			can_buf[4]=BL_State;
			can_buf[5]=Fan_State;
			Can_Send_Msg(can_buf,8);
		}
		CAN_Recv_flag2=Can_Receive_Msg(can_buf);
		if(CAN_Recv_flag2)//接收到有数据
		{			
			printf("CAN收到数据:\r\n");
			for(i=0;i<CAN_Recv_flag2;i++)
			{									    
				printf("%d ",can_buf[i]);
			}
			printf("\r\n");//插入换行
		}	
		Get_Bat_Data();//刷新电池组数据
		
		//Get_Update_Data();//刷新电池组数据并上传PC
		Cell_Balance(BL_VALUE);           //均衡开启条件为压差大于50mV即开启；
		/*-------------------------------------------------------------*/
		/*                     更新电池报警标志并上报						 				 */
		/*-------------------------------------------------------------*/
		if((Batteryval[0]>OV_VALUE)||(Batteryval[1]>OV_VALUE)||(Batteryval[2]>OV_VALUE)||(Batteryval[3]>OV_VALUE)||(Batteryval[4]>OV_VALUE)||(Batteryval[5]>OV_VALUE)||
			(Batteryval[6]>OV_VALUE)||(Batteryval[7]>OV_VALUE)||(Batteryval[8]>OV_VALUE)||(Batteryval[9]>OV_VALUE))
		{
			if(OV==0)
				printf("过压!充电关闭.\r\n");
			OV=1;//过压充电关闭标志
		}
    else if((Batteryval[0]<OV_RCV_VALUE)&&(Batteryval[1]<OV_RCV_VALUE)&&(Batteryval[2]<OV_RCV_VALUE)&&(Batteryval[3]<OV_RCV_VALUE)&&(Batteryval[4]<OV_RCV_VALUE)&&(Batteryval[5]<OV_RCV_VALUE)
				&&(Batteryval[6]<OV_RCV_VALUE)&&(Batteryval[7]<OV_RCV_VALUE)&&(Batteryval[8]<OV_RCV_VALUE)&&(Batteryval[9]<OV_RCV_VALUE))
		{
			if(OV==1)
				printf("过压恢复正常，允许充电.\r\n");
			//IIC1_write_one_byte_CRC(SYS_STAT,0xFF); //清除状态
			OV=0;
		}		
		if((Batteryval[0]<UV_VALUE)||(Batteryval[1]<UV_VALUE)||(Batteryval[2]<UV_VALUE)||(Batteryval[3]<UV_VALUE)||(Batteryval[4]<UV_VALUE)||(Batteryval[5]<UV_VALUE)
			||(Batteryval[6]<UV_VALUE)||(Batteryval[7]<UV_VALUE)||(Batteryval[8]<UV_VALUE)||(Batteryval[9]<UV_VALUE))
		{
			if(UV==0)			
				printf("欠压!放电关闭.\r\n");
			UV=1;//欠压放电关闭标志
		}
		else if((Batteryval[0]>UV_RCV_VALUE)&&(Batteryval[1]>UV_RCV_VALUE)&&(Batteryval[2]>UV_RCV_VALUE)&&(Batteryval[3]>UV_RCV_VALUE)&&(Batteryval[4]>UV_RCV_VALUE)&&(Batteryval[5]>UV_RCV_VALUE)
				&&(Batteryval[6]>UV_RCV_VALUE)&&(Batteryval[7]>UV_RCV_VALUE)&&(Batteryval[8]>UV_RCV_VALUE)&&(Batteryval[9]>UV_RCV_VALUE))
		{
			if(UV==1)
				printf("欠压恢复正常，允许放电.\r\n");	
			//IIC1_write_one_byte_CRC(SYS_STAT,0xFF); //清除状态
			UV=0;			
		}
		if((SysState&0x01)||(SysState&0x02))//如果BQ的SYS_STAT寄存器OCD或OSD位为1，说明过流或短路，关闭充放电MOS管
		{
			if(OC==0)
			{
				printf("过流或短路!充放电关闭.\r\n");
				Close_DSG_CHG();//立刻关闭充放电
			}
			OC=1;//过流充放电关闭标志			
		}
		else//过流或短路恢复正常
		{
			if(OC==1)
				printf("电流恢复正常，允许充放电.\r\n");
			//IIC1_write_one_byte_CRC(SYS_STAT,0xFF); //清除状态
			OC=OC_cnt=0;			
		}
		
		if(Batteryval[12]>FAN_ON_VALUE)//如果温度大于值FAN_ON_VALUE,风扇转动
		{
			PB15_ONOFF(Bit_SET);
			if(Fan_State==0)
				printf("开启风冷.\r\n");
			Fan_State=1;	//风扇开启标志			
		}
		else if(Batteryval[12]<(FAN_ON_VALUE-1))//如果温度小于值FAN_ON_VALUE-1，风扇关闭
		{
			PB15_ONOFF(Bit_RESET);
			if(Fan_State==1)
				printf("风冷关闭.\r\n");
			Fan_State=0;				
		}		
		if(Batteryval[12]>OT_VALUE)//如果温度大于值，关闭充放电MOS管
		{
			if(OT==0)
				printf("过温!充放电关闭.\r\n");
			OT=1;	//过温充放电关闭标志						
		}
		else if(Batteryval[12]<(OT_VALUE-1))//如果温度小于值，打开充放电MOS管
		{
			if(OT==1)
				printf("温度恢复正常，允许充放电.\r\n");
			//IIC1_write_one_byte_CRC(SYS_STAT,0xFF); //清除状态
			OT=0;						
		}
		/*-------------------------------------------------------------*/
		/*                     根据报警标志控制充放电						 				 */
		/*-------------------------------------------------------------*/
		if((OT==0)&&(OC==0))//温度和电流都正常时，具备开启充电或放电的必要条件
		{
			if((OV==0)&&(UV==0))//电压正常允许充放电
				Open_DSG_CHG();
			else if((OV==1)&&(UV==0))//过压不欠压应关闭充电允许放电
				Only_Open_DSG();//只许放电不许充电
			else if((OV==0)&&(UV==1))//欠压不过压应关闭放电允许充电
				Only_Open_CHG();//只许充电不许放电
			else//过压和欠压同时发生，应不做出控制决策，而是报错
				printf("错误！过压和欠压标志同时有效！\r\n");
		}
		else if(OC==1)//过流或短路发生时，不断检查电流是否恢复正常
		{//BQ76930一旦检测到过流或短路，便立刻自动停止放电。BQ标志位被置起时，即使手动开启放电也没有作用，
			//必须先清除标志位才能手动开启放电；如果只清除了BQ标志位，BQ不会自动恢复放电。
			//因此：必须先手动清除标志位,再手动开启放电。			
			OC_cnt++;
			delay_ms(1);
			if(OC_cnt>=100)//每隔一点时间（约100ms），进行一次电流测试
			{
				IIC1_write_one_byte_CRC(SYS_STAT,0xFF); //清除状态
				Open_DSG_CHG();//如果开启放电后，读出的标志位仍为置位，说明过流或短路现象依旧存在。继续反复测试。
			}
		}
		else//过温发生时应关闭充放电
			Close_DSG_CHG();
		// connectFlag=1同服务器建立了连接 
		if(connectFlag == 1) 
		{     
			/*-------------------------------------------------------------*/
			/*                     处理发送缓冲区数据						 */
			/*-------------------------------------------------------------*/
			if(MQTT_TxDataOutPtr != MQTT_TxDataInPtr) //if成立的话，说明发送缓冲区有数据了
			{                
				//3种情况可进入if
				//第1种：0x10 连接报文
				//第2种：0x82 订阅报文，且connectPackFlag置位，表示连接报文成功
				//第3种：subcribePackFlag置位，说明连接和订阅均成功，其他报文可发
				if((MQTT_TxDataOutPtr[2] == 0x10)||((MQTT_TxDataOutPtr[2] == 0x82)&&(connectPackFlag == 1))||(subcribePackFlag == 1)) 
				{    
					if (MQTT_TxDataOutPtr[2] == 0x30) 
					{	
						Send_cnt++;
						if(Send_cnt%4==0)//四个报文
						{
							Send_cnt2++;
							printf("数据报文推送至云服务器(计数：%d)\r\n",Send_cnt2);	
						}
					}
					else 
					{
						printf("发送数据:0x%x\r\n", MQTT_TxDataOutPtr[2]);//串口提示信息
					}
					
					MQTT_TxData(MQTT_TxDataOutPtr);							//发送数据
					MQTT_TxDataOutPtr += TBUFF_UNIT;						//指针下移
					if(MQTT_TxDataOutPtr == MQTT_TxDataEndPtr)				//如果指针到缓冲区尾部了
					{ 
						MQTT_TxDataOutPtr = MQTT_TxDataBuf[0];				//指针归位到缓冲区开头
					}	
				} 				
			}
			/*-------------------------------------------------------------*/
			/*                     处理接收缓冲区数据                      */
			/*-------------------------------------------------------------*/
			if(MQTT_RxDataOutPtr != MQTT_RxDataInPtr) //if成立的话，说明接收缓冲区有数据了	
			{												
				printf("接收到数据:");
				/*-----------------------------------------------------*/
				/*                    处理CONNACK报文                  */
				/*-----------------------------------------------------*/				
				//if判断，如果第一个字节是0x20，表示收到的是CONNACK报文
				//接着我们要判断第4个字节，看看CONNECT报文是否成功
				if(MQTT_RxDataOutPtr[2] == 0x20)
				{             			
					switch(MQTT_RxDataOutPtr[5])
					{					   
						case 0x00 : printf("CONNECT报文成功\r\n");							//串口输出信息	
										connectPackFlag = 1;									//CONNECT报文成功，订阅报文可发
									break;														//跳出分支case 0x00                                              
						case 0x01 : printf("连接已拒绝，不支持的协议版本，准备重启\r\n");    //串口输出信息
									connectFlag = 0;											//connectFlag置零，重启连接
									break;														//跳出分支case 0x01   
						case 0x02 : printf("连接已拒绝，不合格的客户端标识符，准备重启\r\n");//串口输出信息
									connectFlag = 0;                                            //connectFlag置零，重启连接
									break; 														//跳出分支case 0x02 
						case 0x03 : printf("连接已拒绝，服务端不可用，准备重启\r\n");	    //串口输出信息
									connectFlag = 0;											//connectFlag置零，重启连接
									break;														//跳出分支case 0x03
						case 0x04 : printf("连接已拒绝，无效的用户名或密码，准备重启\r\n");	//串口输出信息
									connectFlag = 0;											//connectFlag置零，重启连接						
									break;														//跳出分支case 0x04
						case 0x05 : printf("连接已拒绝，未授权，准备重启\r\n");				//串口输出信息
									connectFlag = 0;											//connectFlag置零，重启连接						
									break;														//跳出分支case 0x05 		
						default   : printf("连接已拒绝，未知状态，准备重启\r\n");		    //串口输出信息 
									connectFlag = 0;											//connectFlag置零，重启连接					
									break;														//跳出分支case default 								
					}				
			    }			
				//if判断，第一个字节是0x90，表示收到的是SUBACK报文
				//接着我们要判断订阅回复，看看是不是成功
				else if(MQTT_RxDataOutPtr[2] == 0x90)
				{ 
					switch(MQTT_RxDataOutPtr[6])
					{					
						case 0x00 :
						case 0x01 : 
									printf("订阅成功\r\n");			//串口输出信息
									subcribePackFlag = 1;				//subcribePackFlag置1，表示订阅报文成功，其他报文可发送
									pingFlag = 0;						//pingFlag清零
									TIM3_ENABLE_30S();					//启动30s的PING定时器	
									//Send_Data();
									TIM2_ENABLE_5S();
									break;								//跳出分支                                             
						default: 
									printf("订阅失败，准备重启\r\n");//串口输出信息 
									connectFlag = 0;					//connectFlag置零，重启连接
									break;								//跳出分支 								
						}					
			    }
				//if判断，第一个字节是0xD0，表示收到的是PINGRESP报文
				else if(MQTT_RxDataOutPtr[2] == 0xD0)
				{ 
					printf("PING报文回复\r\n");                      //串口输出信息 
					if(pingFlag == 1)
					{                   						        //如果pingFlag=1，表示第一次发送
						 pingFlag = 0;    				       			//要清除pingFlag标志
					}
					else if(pingFlag > 1)	
					{ 				 									//如果pingFlag>1，表示是多次发送了，而且是2s间隔的快速发送
						pingFlag = 0;     				      			//要清除pingFlag标志
						TIM3_ENABLE_30S(); 				      			//PING定时器重回30s的时间
					}				
				}	
				//if判断，如果第一个字节是0x30，表示收到的是服务器发来的推送数据
				//我们要提取控制命令
				else if((MQTT_RxDataOutPtr[2] == 0x30))
			    { 
					printf("收到服务器等级0的推送\r\n"); 		   	//串口输出信息 
					MQTT_DealPushdata_Qs0(MQTT_RxDataOutPtr);   //处理等级0推送数据
				}									
				MQTT_RxDataOutPtr += RBUFF_UNIT;                //指针下移
				if(MQTT_RxDataOutPtr == MQTT_RxDataEndPtr)      //如果指针到缓冲区尾部了
				{
					MQTT_RxDataOutPtr = MQTT_RxDataBuf[0];      //指针归位到缓冲区开头              
				}		          
			}//处理接收缓冲区数据的else if分支结尾
						
			/*---------------------------------------------------------------------------------------------------------------------*/
			/*                    							 处理命令缓冲区数据                   		          			         */
			/*---------------------------------------------------------------------------------------------------------------------*/
			if(MQTT_CMDOutPtr != MQTT_CMDInPtr)							  //if成立的话，说明命令缓冲区有数据了	
			{                             		       
				printf("收到远程控制信息:%s\r\n",&MQTT_CMDOutPtr[2]);              //串口输出信息
				/*处理控制数据*/
				OV_VALUE=(MQTT_CMDOutPtr[3]-48)*1000+(MQTT_CMDOutPtr[4]-48)*100+(MQTT_CMDOutPtr[5]-48)*10+(MQTT_CMDOutPtr[6]-48)*1;
				printf("New OV_VALUE:%d\r\n",OV_VALUE);				//串口输出信息	
				OV_RCV_VALUE=(MQTT_CMDOutPtr[8]-48)*1000+(MQTT_CMDOutPtr[9]-48)*100+(MQTT_CMDOutPtr[10]-48)*10+(MQTT_CMDOutPtr[11]-48)*1;
				printf("New OV_RCV_VALUE:%d\r\n",OV_RCV_VALUE);				//串口输出信息
				UV_VALUE=(MQTT_CMDOutPtr[13]-48)*1000+(MQTT_CMDOutPtr[14]-48)*100+(MQTT_CMDOutPtr[15]-48)*10+(MQTT_CMDOutPtr[16]-48)*1;
				printf("New UV_VALUE:%d\r\n",UV_VALUE);				//串口输出信息	
				UV_RCV_VALUE=(MQTT_CMDOutPtr[18]-48)*1000+(MQTT_CMDOutPtr[19]-48)*100+(MQTT_CMDOutPtr[20]-48)*10+(MQTT_CMDOutPtr[21]-48)*1;
				printf("New UV_RCV_VALUE:%d\r\n",UV_RCV_VALUE);				//串口输出信息
				FAN_ON_VALUE=(MQTT_CMDOutPtr[23]-48)*10+(MQTT_CMDOutPtr[24]-48)*1;
				printf("New FAN_ON_VALUE:%d\r\n",FAN_ON_VALUE);				//串口输出信息
				OT_VALUE=(MQTT_CMDOutPtr[26]-48)*10+(MQTT_CMDOutPtr[27]-48)*1;
				printf("New OT_VALUE:%d\r\n",OT_VALUE);				//串口输出信息
				if(MQTT_CMDOutPtr[31]==0x5d)//BL_VALUE两位数
					BL_VALUE=(MQTT_CMDOutPtr[29]-48)*10+(MQTT_CMDOutPtr[30]-48)*1;
				else//BL_VALUE三位数
					BL_VALUE=(MQTT_CMDOutPtr[29]-48)*100+(MQTT_CMDOutPtr[30]-48)*10+(MQTT_CMDOutPtr[31]-48)*1;
				printf("New BL_VALUE:%d\r\n",BL_VALUE);				//串口输出信息
				
				Save_Bat_24C02();//保存数据至EEPROM
				
				MQTT_CMDOutPtr += CBUFF_UNIT;				//指针下移
				if(MQTT_CMDOutPtr == MQTT_CMDEndPtr)	    //如果指针到缓冲区尾部了
				MQTT_CMDOutPtr = MQTT_CMDBuf[0];			//指针归位到缓冲区开头					
			}	//connectFlag=1的if分支的结尾
		}
	/*--------------------------------------------------------------------*/
	/*      connectFlag=0同服务器断开了连接,我们要重启连接服务器            */
	/*--------------------------------------------------------------------*/
		else
		{ 
			printf("需要连接服务器\r\n");               //串口输出信息
			TIM_Cmd(TIM4, DISABLE);                        //关闭TIM4 
			TIM_Cmd(TIM3, DISABLE);                        //关闭TIM3  
			WiFi_RxCounter = 0;                            //WiFi接收数据量变量清零                        
			memset(WiFi_RX_BUF, 0, WiFi_RXBUFF_SIZE);      //清空WiFi接收缓冲区 
			if(WiFi_Connect_IoTServer() == 0)			   //如果WiFi连接云服务器函数返回0，表示正确，进入if
			{   			     
				printf("建立TCP连接成功\r\n");          //串口输出信息
				connectFlag = 1;                           //connectFlag置1，表示连接成功	
				WiFi_RxCounter = 0;                        //WiFi接收数据量变量清零                        
				memset(WiFi_RX_BUF, 0, WiFi_RXBUFF_SIZE);  //清空WiFi接收缓冲区 
				MQTT_Buff_Init();                          //初始化发送缓冲区 
				TIM3_ENABLE_2S();											//发送PING报文以便检查与云平台的连接				
			}				
		}
		
	}	 
}



