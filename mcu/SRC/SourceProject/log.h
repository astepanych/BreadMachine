#pragma once
#include <stdint.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include "semphr.h"
#include <portmacro.h>
#include <stm32f4xx_flash.h>


class LOG {
public:
	LOG();
	~LOG();
	void log(const char *msg);
	uint8_t getLogBuf(const uint16_t len, uint8_t *data);
	uint16_t getLogBufLength();
	static LOG &instance();
	void eraseLog();
	

private:
	xSemaphoreHandle xSem;
	uint16_t indexFill{0};
	uint32_t indexProc{0};
	
	
	
};

