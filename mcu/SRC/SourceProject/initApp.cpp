
#include <initTasks.h>
#include <AppCore.h>
#include "stm32f4xx_rcc.h"
#include "stm32f4xx_rtc.h"

#define SIZE_LOG_UART_BUF 32
static uint8_t bufLogUart[SIZE_LOG_UART_BUF];

static void SystemClock_Config(void)
{
	RCC_HSEConfig(RCC_HSE_ON);
	
	ErrorStatus res =  RCC_WaitForHSEStartUp();
	
#if (HSE_VALUE==8000000)
	RCC_PLLConfig(RCC_PLLSource_HSE, 4, 64, 8, 4);
#elif (HSE_VALUE==20000000)
	RCC_PLLConfig(RCC_PLLSource_HSE, 10, 64, 8, 4);
#endif
	RCC_PLLCmd(ENABLE);
	
	RCC_SYSCLKConfig(RCC_SYSCLKSource_PLLCLK);
	
	
	asm(" nop");
}

volatile static uint32_t CPU_IDLE = 0;

uint32_t GetCPU_IDLE(void) {
	return CPU_IDLE;
}


static uint32_t _GET_DIFF(portTickType cur, portTickType prev) {
	return (cur - prev);
}
portTickType LastTick1;
portTickType LastTick2;
extern "C" void vApplicationIdleHook(void)
{
	static portTickType LastTick; 
	static uint32_t count; //наш труд¤га счетчик
	static uint32_t max_count; //максимальное значение счетчика, вычисл¤етс¤ при калибровке и соответствует 100% CPU idle
	
	count++; //приращение счетчика

	//если прошло 1000 тиков (1 сек дл¤ моей платфрмы)
	if (_GET_DIFF(xTaskGetTickCount(), LastTick) > 5) {
		LastTick = xTaskGetTickCount();
		if (count > max_count) max_count = count; //это калибровка
		CPU_IDLE = 100 - 100 * count / max_count; //вычисл¤ем текущую загрузку
		count = 0; //обнул¤ем счетчик
	}
	if (LOG::instance().getLogBufLength() != 0) {
		uint16_t len = LOG::instance().getLogBuf(SIZE_LOG_UART_BUF, bufLogUart);
		uart2.write(bufLogUart, len);
	}
	//IwdgManager::getInstance().refresh();
}



int main()
{
		if (!(FLASH_OB_GetUser()&1)) {
		// 1. Разблокировать option bytes
		FLASH_OB_Unlock();

		// 2. Запрограммировать user option byte с выбором Software IWDG
		//    (остальные параметры — Stop/Standby — оставьте как есть)
		FLASH_OB_UserConfig(OB_IWDG_SW, OB_STOP_NoRST, OB_STDBY_NoRST);

		// 3. Запустить загрузку option bytes (МК перезагрузится)
		FLASH_OB_Launch();
		__disable_irq(); 

		// Запускаем системный сброс
		NVIC_SystemReset(); 

		// Эта точка никогда не будет достигнута
		while (1) {} 
	}
	SystemClock_Config();
	
	AppCore::instance();
	
	vTaskStartScheduler();
	return 0;
}