// IwdgManager.h
#ifndef IWDG_MANAGER_H
#define IWDG_MANAGER_H

#include "stm32f4xx.h"
#include "stm32f4xx_iwdg.h"
#include "stm32f4xx_rcc.h"

class IwdgManager {
public:
	// Предделитель тактовой частоты счётчика IWDG
	enum class Prescaler : uint8_t {
		Div4   = IWDG_Prescaler_4,
		Div8   = IWDG_Prescaler_8,
		Div16  = IWDG_Prescaler_16,
		Div32  = IWDG_Prescaler_32,
		Div64  = IWDG_Prescaler_64,
		Div128 = IWDG_Prescaler_128,
		Div256 = IWDG_Prescaler_256
	};

	// Запрет копирования и перемещения
	IwdgManager(const IwdgManager&)            = delete;
	IwdgManager& operator=(const IwdgManager&) = delete;
	IwdgManager(IwdgManager&&)                 = delete;
	IwdgManager& operator=(IwdgManager&&)      = delete;

	// Получение единственного экземпляра
	static IwdgManager& getInstance() {
		static IwdgManager instance;
		return instance;
	}

	// Однократная инициализация IWDG.
	// Возвращает false, если уже был инициализирован.
	bool init(Prescaler prescaler, uint16_t reload) {
		if (m_initialized) {
			return false;
		}

		

		m_prescaler = prescaler;
		m_reload    = reload & 0x0FFF; // Маска на 12 бит (0..4095)
		
		// 1. Запустить IWDG (таймер начнёт считать с 0xFFF)
		
		IWDG_Enable(); // 0xCCCC
		// 2. Разрешить запись в PR и RLR
		IWDG_WriteAccessCmd(IWDG_WriteAccess_Enable); // 0x5555
		
		// 3. Записать предделитель и reload
		IWDG_SetPrescaler(static_cast<uint8_t>(m_prescaler));
		IWDG_SetReload(m_reload);

		// 4. Дождаться завершения обновления (RVU/PVU = 0)
	// 4. (Опционально, но полезно) Ждём обновления регистров.
    //    Флаги PVU и RVU сбрасываются аппаратно после применения новых значений.


		// 5. Покормить, чтобы стартовать с новым reload
		IWDG_ReloadCounter(); // 0xAAAA


		


		m_initialized = true;
		return true;
	}

	// «Кормление» таймера
	void refresh() {
		IWDG_ReloadCounter();
	}

	// Проверка, был ли последний сброс вызван IWDG
	static bool wasResetByIwdg() {
		return (RCC_GetFlagStatus(RCC_FLAG_IWDGRST) != RESET);
	}

	// Очистка флага сброса IWDG (обычно вызывается один раз при старте)
	static void clearResetFlag() {
		RCC_ClearFlag();
	}

	bool isInitialized() const { return m_initialized; }

private:
	IwdgManager() {
		m_prescaler  = Prescaler::Div64;
		m_reload     = 0x0FFF;
		m_initialized = false;
	};
	~IwdgManager() = default;

	Prescaler m_prescaler  = Prescaler::Div64;
	uint16_t  m_reload     = 0x0FFF;
	bool      m_initialized = false;
};

#endif // IWDG_MANAGER_H