#include "Rtc.h"

#include "stm32f4xx.h"
#include "stm32f4xx_rtc.h"
#include "stm32f4xx_rcc.h"
#include "stm32f4xx_pwr.h"
//#include "system_stm32f4xx.h"  // напр€мую не используетс€

#include <stdio.h>

/// ћагическое значение в backup-регистре: признак того, что RTC уже настроен
static constexpr uint32_t RTC_INIT_MAGIC = 0xA5A5;

Rtc &Rtc::instance() {
	static Rtc obj;
	return obj;
}

void Rtc::initRtc() {
	// –азрешаем доступ к backup-домену (RTC, backup-регистры, BDCR)
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR, ENABLE);
	PWR_BackupAccessCmd(ENABLE);

	if (RTC_ReadBackupRegister(RTC_BKP_DR0) != RTC_INIT_MAGIC) {
		// --- ѕервый запуск: сбрасываем backup-домен и настраиваем RTC ---
		// Ѕез сброса нельз€ изменить RTCSEL: эти биты пишутс€ только при
		// RTCEN = 0 и после backup-сброса.
		RCC_BackupResetCmd(ENABLE);
		RCC_BackupResetCmd(DISABLE);

		// ¬ключаем LSE и ждЄм его готовности
		RCC_LSEConfig(RCC_LSE_ON);
		while (!(RCC->BDCR & RCC_BDCR_LSERDY))
			asm("nop");

		// ¬ыбираем LSE источником тактировани€ RTC.
		// ¬ј∆Ќќ: RTC_RTCCLKConfig должен вызыватьс€ ƒќ RTC_RTCCLKCmd,
		// потому что биты RTCSEL[1:0] можно мен€ть только при RTCEN = 0.
		RCC_RTCCLKConfig(RCC_RTCCLKSource_LSE);
		RCC_RTCCLKCmd(ENABLE);

		// ∆дЄм синхронизации shadow-регистров RTC (флаг RSF)
		RTC_WaitForSynchro();

		// »нициализаци€ RTC. RTC_StructInit задаЄт прескалеры
		// 0x7F и 0xFF ? 128 * 256 = 32 768 ? 1 √ц (дл€ LSE).
		RTC_InitTypeDef rtc;
		RTC_StructInit(&rtc);
		rtc.RTC_HourFormat = RTC_HourFormat_24;
		RTC_Init(&rtc);

		// ѕомечаем, что RTC настроен Ч при следующем запуске setup
		// выполн€тьс€ не будет
		RTC_WriteBackupRegister(RTC_BKP_DR0, RTC_INIT_MAGIC);
	}
	else {
		// RTC уже был настроен ранее Ч просто синхронизируемс€
		RTC_WaitForSynchro();
		//setTime(13, 31, 0);
		//setDate(26, 12, 21);
	}
}

void Rtc::getTime(uint8_t &h, uint8_t &m, uint8_t &s) const {
	RTC_TimeTypeDef time;
	RTC_GetTime(RTC_Format_BIN, &time);
	h = time.RTC_Hours;
	m = time.RTC_Minutes;
	s = time.RTC_Seconds;
}

void Rtc::getDate(uint16_t &y, uint8_t &m, uint8_t &d) const {
	RTC_DateTypeDef date;
	RTC_GetDate(RTC_Format_BIN, &date);
	y = date.RTC_Year; // 0..99 Ч годы от 2000
	m = date.RTC_Month; // 1..12
	d = date.RTC_Date; // 1..31
}

void Rtc::setTime(const uint8_t &h, const uint8_t &m, const uint8_t &s) {
	// ќбнул€ем все пол€ (в т.ч. RTC_H12), иначе в них будет мусор
	RTC_TimeTypeDef time = {};
	time.RTC_Hours   = h;
	time.RTC_Minutes = m;
	time.RTC_Seconds = s;
	RTC_SetTime(RTC_Format_BIN, &time);
}

void Rtc::setDate(const uint8_t &y, const uint8_t &m, const uint8_t &d) {
	RTC_DateTypeDef date = {};
	date.RTC_Year  = y;
	date.RTC_Month = m;
	date.RTC_Date  = d;
	RTC_SetDate(RTC_Format_BIN, &date);
}

uint8_t Rtc::getHour() const {
	RTC_TimeTypeDef time;
	RTC_GetTime(RTC_Format_BIN, &time);
	return time.RTC_Hours;
}

uint8_t Rtc::getMinute() const {
	RTC_TimeTypeDef time;
	RTC_GetTime(RTC_Format_BIN, &time);
	return time.RTC_Minutes;
}

time_t Rtc::getTimeEpoch() const {
	// „итаем TR, затем DR Ч это даЄт согласованный снимок времени и даты
	// (см. Reference Manual, раздел "Synchronization / shadow registers"):
	// при чтении TR защЄлкиваютс€ shadow-регистры, при чтении DR Ч отпускаютс€.
	RTC_TimeTypeDef time;
	RTC_GetTime(RTC_Format_BIN, &time);
	RTC_DateTypeDef date;
	RTC_GetDate(RTC_Format_BIN, &date);

	// ¬Ќ»ћјЌ»≈:
	//   RTC_Year  Ч годы от 2000 (0..99), tm_year Ч от 1900 ? +100
	//   RTC_Month Ч 1..12,              tm_mon  Ч 0..11   ? -1
	tm t = {};
	t.tm_year  = date.RTC_Year + 100;
	t.tm_mon   = date.RTC_Month - 1;
	t.tm_mday  = date.RTC_Date;
	t.tm_hour  = time.RTC_Hours;
	t.tm_min   = time.RTC_Minutes;
	t.tm_sec   = time.RTC_Seconds;
	t.tm_isdst = 0; // без перехода на летнее врем€
	return mktime(&t);
}

const char *Rtc::getDateTimeString() const {
	getDateTimeString(m_buf, sizeof(m_buf));
	return m_buf;
}

bool Rtc::getDateTimeString(char *buf, size_t len) const {
	if (!buf || len < DATE_TIME_STR_SIZE)
		return false;

	// —огласованное чтение: сначала TR, потом DR
	RTC_TimeTypeDef time;
	RTC_GetTime(RTC_Format_BIN, &time);
	RTC_DateTypeDef date;
	RTC_GetDate(RTC_Format_BIN, &date);

	// ‘ормат: "2024-12-31 23:59:59" Ч ровно 19 символов + '\0' = 20 байт
	snprintf(buf,
		len,
		"%04u-%02u-%02u %02u:%02u:%02u",
		(unsigned)(date.RTC_Year + 2000),
		(unsigned)date.RTC_Month,
		(unsigned)date.RTC_Date,
		(unsigned)time.RTC_Hours,
		(unsigned)time.RTC_Minutes,
		(unsigned)time.RTC_Seconds);
	return true;
}