#include "AppCore.h"
#include "queue.h"
#include "stdlib.h"
#include <DriverSdCard.h>

static void tskPeriodic(void *p) {
	AppCore::instance().taskPeriodic();
}
static void tskControlInPins(void *p) {
	AppCore::instance().taskControlInPins();
}

static void tskControlLog(void *p) {
	AppCore::instance().taskLog();
}
static void tskControlSound(void *p) {
	//AppCore::instance().taskControlSound();
}

static void tskControlDamper(void *p) {
	AppCore::instance().taskControlDamper();
}

void AppCore::initTasks()
{
	xSemPeriodic = xSemaphoreCreateBinary();

	xReturned = xTaskCreate(
	                        tskPeriodic,       /* Function that implements the task. */
		"Period",          /* Text name for the task. */
		512,      /* Stack size in words, not bytes. */
		(void *) 1,    /* Parameter passed into the task. */
		tskIDLE_PRIORITY,/* Priority at which the task is created. */
		&xHandle); /* Used to pass out the created task's handle. */

#ifndef CONTROL_PIN
	xReturned = xTaskCreate(
	tskControlInPins,       /* Function that implements the task. */
		"CtrlInPins",          /* Text name for the task. */
		256,      /* Stack size in words, not bytes. */
		(void *) 1,    /* Parameter passed into the task. */
		tskIDLE_PRIORITY,/* Priority at which the task is created. */
		&xHandlePull); /* Used to pass out the created task's handle. */
#endif

	xSemTaskLog = xSemaphoreCreateBinary();
//	xSemTaskCtrlSound = xSemaphoreCreateBinary();
//	xSemAccessCtrlSound = xSemaphoreCreateBinary();
	xReturned = xTaskCreate(
					tskControlLog,       /* Function that implements the task. */
		"CrtlLeds",          /* Text name for the task. */
		1024,      /* Stack size in words, not bytes. */
		(void *) 1,    /* Parameter passed into the task. */
		tskIDLE_PRIORITY,/* Priority at which the task is created. */
		&xHandleLog); /* Used to pass out the created task's handle. */
    
//	xReturned = xTaskCreate(
//	tskControlSound,       /* Function that implements the task. */
//		"CtrlSound",          /* Text name for the task. */
//		256,      /* Stack size in words, not bytes. */
//		(void *) 1,    /* Parameter passed into the task. */
//		tskIDLE_PRIORITY,/* Priority at which the task is created. */
//		&xHandleTaksCtrlSound); /* Used to pass out the created task's handle. */


	xSemTaskCtrlDamper = xSemaphoreCreateBinary();
	queDamper = xQueueCreate(SIZE_QUEUE_DAMPER, sizeof(DamperControl));
	xReturned = xTaskCreate(
	tskControlDamper,       /* Function that implements the task. */
		"CtrlDamper",          /* Text name for the task. */
		512,      /* Stack size in words, not bytes. */
		(void *) 1,    /* Parameter passed into the task. */
		tskIDLE_PRIORITY+3,/* Priority at which the task is created. */
		&xHandleTaskCtrlDamper); /* Used to pass out the created task's handle. */


}
#include  "FATFS/App/fatfs.h"
#define NUM_BUF_FILE 2
#define SIZE_BUF_FILE (256)
#define SIZE_LOG_UART_BUF 32
uint8_t bufFile[NUM_BUF_FILE][SIZE_BUF_FILE];
uint8_t *pBufWrite = nullptr;
uint8_t *pBufFill = bufFile[0];
bool isFileOpen = false;
bool isSyncFile = false;
uint16_t indexFill = 0;
uint16_t cntWriteBlock = 0;
//FIL fileLog; /* File object for USER */


void AppCore::taskLog(void *p)
{

	static uint8_t bufLogUart[SIZE_LOG_UART_BUF];
	int timeout = 0;
	initDriverSdCard();
	while (true) {
		xSemaphoreTake(xSemTaskLog, pdMS_TO_TICKS(10));
		
		while (LOG::instance().getLogBufLength() != 0) {
			uint16_t len = LOG::instance().getLogBuf(SIZE_LOG_UART_BUF, bufLogUart);
			uart2.write(bufLogUart, len);

			
			if (len < SIZE_BUF_FILE - indexFill) {
				memcpy(pBufFill + indexFill, bufLogUart, len);
				indexFill += len;
			}
			else {
				memcpy(pBufFill + indexFill, bufLogUart, SIZE_BUF_FILE - indexFill);
				pBufWrite = pBufFill;
				pBufFill = (pBufFill == bufFile[0]) ? bufFile[1] : bufFile[0];
				len -=  (SIZE_BUF_FILE - indexFill);
				memcpy(pBufFill, bufLogUart + SIZE_BUF_FILE - indexFill, len);
				indexFill = len;
				if (!isFileOpen) {
					if (f_open(&USERFile, "log2.txt", FA_OPEN_ALWAYS | FA_WRITE | FA_READ) == FR_OK) {
						isFileOpen = true;
						INT size = f_size(&USERFile);
						if (f_lseek(&USERFile, f_size(&USERFile)) != FR_OK) {
						
							f_close(&USERFile);
							isFileOpen = false; // переоткрыть на следующей итерации
						}

						INT kkk = f_tell(&USERFile);
						asm("nop");
					}
				}

				if (isFileOpen) {

					UINT writetedBytes = 0;
					FRESULT res = f_write(&USERFile, pBufWrite, SIZE_BUF_FILE, &writetedBytes);
					BYTE error = f_error(&USERFile);
					if (res != FR_OK || writetedBytes != SIZE_BUF_FILE) {
						f_close(&USERFile);
						isFileOpen = false;
						asm("nop");
					}
					//vTaskDelay(30 / portTICK_PERIOD_MS);
					cntWriteBlock++;
					if (cntWriteBlock % 2 == 0) 
					{
						//FRESULT r = f_sync(&fileLog);
						//if (r != FR_OK) 
						{ 
							f_close(&USERFile);
							isFileOpen = false;
							asm("nop"); /* обработка */ 
							vTaskDelay(100 / portTICK_PERIOD_MS);
						}
						//f_close(&fileLog);
						//isFileOpen = false;
					}
				}
			}
		}
	}
}
/*
void AppCore::taskControlSound(void *p)
{
	int timeout = 0; 
	int cntBeep = 0;
	xSemaphoreGive(xSemAccessCtrlSound);
	while (true) {
		xSemaphoreTake(xSemTaskCtrlSound, pdMS_TO_TICKS(500));

		xSemaphoreTake(xSemAccessCtrlSound, portMAX_DELAY);
		
		xSemaphoreGive(xSemAccessCtrlSound);
	}

}*/


void AppCore::pushEventDamper(uint16_t id, uint16_t param) {
	DamperControl cmd(id, param);
	xQueueSendFromISR(queDamper,&cmd,0);
	xSemaphoreGiveFromISR(xSemTaskCtrlDamper, NULL);
}

void AppCore::taskControlDamper(void *p)
{
	int timeout = 0; 
	int cntBeep = 0;
	int cntContolAvg = 0;
	DamperControl cmd;

	while (true) {
		xSemaphoreTake(xSemTaskCtrlDamper, pdMS_TO_TICKS(100));
		if (xQueueReceive(queDamper, &cmd, 0) == pdTRUE) {
			switch (cmd.idEvent) {
				case CloseDamperTimer:
				LOG::instance().log("Сработал таймер закрытия шибера");
				xTimerStop(timerDamper, 0);
				if (m_statesWork.isModeIdleControlTemperature) {
					//gpio->setPin(GpioDriver::MainHood, GpioDriver::StatePinZero);
					//gpio->setPin(GpioDriver::PinFanFastSpeed, (GpioDriver::StatePinZero));
					//gpio->setPin(GpioDriver::HoodVisor, GpioDriver::StatePinZero);
				}

				case CloseDamper:
					LOG::instance().log("Damper close");
					if (moveDamperToStartPositon() == false) {
						// TODO: Вывести ошибку - шибер не достиг нулевого положения за время таймаута
						showIconError(DamperFailure);
					}
					targetDamper = 0;
					gpio->setPin(GpioDriver::MainHood, GpioDriver::StatePinZero);
				 break;
				 case MoveDamperOnePosition:
					 // Обработка срабатывания датчика (активный низкий уровень)
					 if ((cmd.targetPosition && m_signedStateDamper == 1) || (!cmd.targetPosition && m_signedStateDamper == -1)) {
						 // Обновляем текущее положение заслонки
						 m_stateDamper += m_signedStateDamper;

						 // Проверяем, достигли ли целевого положения или границ
						 bool isTargetPosition = (targetDamper == m_stateDamper);
						 bool isMinPosition = (m_stateDamper == 0);
						 bool isMaxPosition = (m_stateDamper >= 120);

						 if (isTargetPosition || isMinPosition || isMaxPosition) {
							 // Останавливаем движение заслонки
							 gpio->setPin(GpioDriver::PinShiberO, GpioDriver::StatePinZero);
							 gpio->setPin(GpioDriver::PinShiberX, GpioDriver::StatePinZero);
							 // Достигли целевой позиции или границы - останавливаемся
							 m_signedStateDamper = 0;
							 xTimerStop(timerDamper,0);
							 //targetDamper = -1;
						 }
						 if (isMinPosition) {
							gpio->setPin(GpioDriver::MainHood, GpioDriver::StatePinZero);
						 }
					 }
					 break;
				 case OpenDamper:
					
					targetDamper = cmd.targetPosition;
					LOG::instance().logf("Damper open. Pos = %d", targetDamper);
					gpio->setPin(GpioDriver::MainHood, GpioDriver::StatePinOne);
					startMoveDamper();
					break;
				case StopDamper:
				case TimeoutEventDamper:
					LOG::instance().log("Шибера достиг целевого положения");
					gpio->setPin(GpioDriver::PinShiberX, (GpioDriver::StatePinZero));
					gpio->setPin(GpioDriver::PinShiberO, (GpioDriver::StatePinZero));
					m_signedStateDamper = 0;
					m_stateDamper = currentWorkMode.stages[currentStage].damper[m_currentIndexDamper].state;
				 break;
				default:
					break;
			}
		}
		float avg = adc->value3();
		if (avg > avgBlock) {

			cntContolAvg += 1;
			if (cntContolAvg > 10) {
				gpio->setPin(GpioDriver::PinShiberO, GpioDriver::StatePinZero);
				gpio->setPin(GpioDriver::PinShiberX, GpioDriver::StatePinZero);
				m_signedStateDamper = 0;
				m_stateDamper = currentWorkMode.stages[currentStage].damper[m_currentIndexDamper].state;
			}
				
		}
		else {
			cntContolAvg = 0;
		}

	}

}

void AppCore::startMoveDamper() {

	// Активируем привод шибера
	if (targetDamper > m_stateDamper)
		openDamper();
	else if (targetDamper < m_stateDamper)
		closeDamper();
	else return;

	int timeout = abs(static_cast<int>(targetDamper - m_stateDamper))*timeoutMoveAllDamper / 8;
	xTimerChangePeriod(timerDamper, timeout, 0);
	xTimerStart(timerDamper, 0);

}



