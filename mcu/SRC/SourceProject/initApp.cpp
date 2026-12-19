
#include <initTasks.h>
#include <AppCore.h>
#include "stm32f4xx_rcc.h"
#include "stm32f4xx_rtc.h"
#include "stm32f4xx_pwr.h"

#define SIZE_LOG_UART_BUF 32
static uint8_t bufLogUart[SIZE_LOG_UART_BUF];

static void SystemClock_Config(void)
{
	// 1. Сбрасываем настройки RCC (возвращаемся на HSI и выключаем PLL, если он был включен в SystemInit)
	RCC_DeInit();

	// 2. Включаем внешний кварц HSE
	RCC_HSEConfig(RCC_HSE_ON);
	ErrorStatus res = RCC_WaitForHSEStartUp();

	if (res == SUCCESS) {
		// 3. Включаем тактирование блока питания и ставим режим Scale 1 (обязательно для 168 МГц)
		RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR, ENABLE);
		PWR_MainRegulatorModeConfig(PWR_Regulator_Voltage_Scale1);

		// 4. Настраиваем задержку Flash (5 циклов для 168 МГц) и кэш до повышения частоты!
		FLASH_PrefetchBufferCmd(ENABLE);
		FLASH_InstructionCacheCmd(ENABLE);
		FLASH_DataCacheCmd(ENABLE);
		FLASH_SetLatency(FLASH_Latency_5);

		// 5. Настраиваем делители шин AHB, APB2, APB1
		RCC_HCLKConfig(RCC_SYSCLK_Div1); // HCLK = 168 МГц
		RCC_PCLK2Config(RCC_HCLK_Div2); // PCLK2 = 84 МГц (макс. 84 МГц)
		RCC_PCLK1Config(RCC_HCLK_Div4); // PCLK1 = 42 МГц (макс. 42 МГц)

		// 6. Настраиваем PLL (выходная частота 168 МГц, USB = 48 МГц)
#if (HSE_VALUE == 8000000)
		        // 8 МГц / 4 = 2 МГц -> * 168 = 336 МГц -> / 2 = 168 МГц (USB: 336 / 7 = 48 МГц)
		RCC_PLLConfig(RCC_PLLSource_HSE, 4, 168, 2, 7);
#elif (HSE_VALUE == 20000000)
		// 20 МГц / 10 = 2 МГц -> * 168 = 336 МГц -> / 2 = 168 МГц (USB: 336 / 7 = 48 МГц)
		RCC_PLLConfig(RCC_PLLSource_HSE, 10, 168, 2, 7);
#else
#error "Unsupported HSE_VALUE!"
#endif

		// 7. Включаем PLL и обязательно ждем его стабилизации
		RCC_PLLCmd(ENABLE);
		while (RCC_GetFlagStatus(RCC_FLAG_PLLRDY) == RESET) {}

		// 8. Переключаем системное тактирование на PLL и ждем подтверждения
		RCC_SYSCLKConfig(RCC_SYSCLKSource_PLLCLK);
		while (RCC_GetSYSCLKSource() != 0x08) {}

		// 9. Обновляем системную переменную SystemCoreClock
		SystemCoreClockUpdate();
	}
	else {
		// Сюда попадем, если кварц не завелся (проверить пайку, конденсаторы или HSE_VALUE)
		while (1) {}
	}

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