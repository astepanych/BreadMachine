#pragma once

#include <stdint.h>
#include <stddef.h>
#include <time.h>

/**
 * @brief Класс-обёртка над аппаратным RTC STM32F407.
 *
 * Реализован как синглтон (Meyers). RTC тактируется от LSE (32 768 Гц),
 * что обеспечивает независимость хода часов от основного тактирования
 * и работу от VBAT при выключенном МК.
 *
 * Инициализация выполняется только один раз — признак хранится в
 * backup-регистре RTC_BKP_DR0. При последующих запусках (в т.ч. после
 * перезапуска отладчика) время продолжает идти с того места, где
 * остановилось.
 */
class Rtc {
public:
	/// Доступ к единственному экземпляру
	static Rtc &instance();

	/// Инициализация RTC. При первом запуске настраивает LSE и прескалеры,
	/// при повторных — только синхронизирует регистры.
	void initRtc();

	/// Получить текущее время: часы (0..23), минуты (0..59), секунды (0..59)
	void getTime(uint8_t &h, uint8_t &m, uint8_t &s) const;

	/// Получить текущую дату: год (0..99, от 2000), месяц (1..12), день (1..31)
	void getDate(uint16_t &y, uint8_t &m, uint8_t &d) const;

	/// Установить время
	void setTime(const uint8_t &h, const uint8_t &m, const uint8_t &s);

	/// Установить дату (год — 0..99 от 2000)
	void setDate(const uint8_t &y, const uint8_t &m, const uint8_t &d);

	/// Текущие часы (0..23)
	uint8_t getHour() const;

	/// Текущие минуты (0..59)
	uint8_t getMinute() const;

	/// Текущее время как Unix-эпоха (секунды с 1970-01-01 00:00:00 UTC)
	/// (переименовано из getTimeBeginEpoh; исправлен баг с годом/месяцем)
	time_t getTimeEpoch() const;

	/// Строка "YYYY-MM-DD HH:MM:SS" во внутреннем буфере класса.
	/// ВНИМАНИЕ: не thread-safe. Указатель действителен до следующего
	/// вызова любого из методов getDateTimeString().
	const char *getDateTimeString() const;

	/// Заполнить пользовательский буфер строкой "YYYY-MM-DD HH:MM:SS".
	/// @param buf  буфер
	/// @param len  размер буфера (минимум 20 байт: 19 символов + '\0')
	/// @return true при успехе, false если буфер слишком мал
	bool getDateTimeString(char *buf, size_t len) const;

private:
	Rtc() = default;
	Rtc(const Rtc &) = delete;
	Rtc &operator=(const Rtc &) = delete;

	/// Размер строки "2024-12-31 23:59:59\0" = 19 + 1 = 20
	static constexpr size_t DATE_TIME_STR_SIZE = 20;
	mutable char m_buf[DATE_TIME_STR_SIZE] = {};
};