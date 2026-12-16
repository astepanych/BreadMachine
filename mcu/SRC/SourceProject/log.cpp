#include <log.h>
#include <string.h>
#include <Rtc.h>
#include <stdio.h>
#include <Uart1.h>

#define bufLogSize 4096//должно быть кратно степени 2
static uint8_t bufLog[bufLogSize];

LOG::LOG() {
	
	xSem = xSemaphoreCreateBinary();
	xSemaphoreGive(xSem);
	
}

LOG::~LOG() {
}
LOG &LOG::instance()
{
	static LOG obj;
	return obj;

}

void LOG::log(const char *msg)
{
	xSemaphoreTake(xSem, portMAX_DELAY);
	int len = strlen(msg);
	for (int i = 0; i < len; i++) {
		bufLog[indexFill] = *(msg + i); 
		indexFill = (indexFill + 1) & (bufLogSize - 1);
	}
	
	xSemaphoreGive(xSem);
}
uint8_t LOG::getLogBuf(const uint16_t len, uint8_t *data)
{	xSemaphoreTake(xSem, portMAX_DELAY);
	int l = (indexFill + bufLogSize - indexProc) % bufLogSize > len ? len : (indexFill + bufLogSize - indexProc) % bufLogSize;
	for (int i = 0; i < l; i++) {
		data[i] = bufLog[indexProc]; 
		indexProc = (indexProc + 1) & (bufLogSize - 1);
	}
	xSemaphoreGive(xSem);
	return l;
}
uint16_t LOG::getLogBufLength()
{
	xSemaphoreTake(xSem, portMAX_DELAY);
	uint16_t len =  (indexFill + bufLogSize - indexProc) % bufLogSize;
	xSemaphoreGive(xSem);
	return len;
}

void LOG::eraseLog() {

}