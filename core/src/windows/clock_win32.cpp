#include <core/clock.h>
#include <core/assert.h>

#include <windows.h>

namespace Core {

	static i64 QpcNow() {
		LARGE_INTEGER li{};
		QueryPerformanceCounter(&li);
		return static_cast<i64>(li.QuadPart);
	}

	void Clock::init() {
		LARGE_INTEGER freq{};
		const BOOL ok = QueryPerformanceFrequency(&freq);
		CORE_ASSERT(ok && freq.QuadPart > 0);

		this->m_qpcFreq = static_cast<i64>(freq.QuadPart);
		this->m_startCounter = QpcNow();
		this->m_prevCounter = m_startCounter;

#if !defined(NDEBUG)
		this->m_initialized = true;
#endif
	}

	f64 Clock::nowSeconds() const {
#if !defined(NDEBUG)
		CORE_ASSERT(this->m_initialized);
#endif
		CORE_ASSERT(this->m_qpcFreq > 0);

		const i64 now = QpcNow();
		return static_cast<f64>(now - this->m_startCounter) / static_cast<f64>(this->m_qpcFreq);
	}

	f64 Clock::tick() {
#if !defined(NDEBUG)
		CORE_ASSERT(this->m_initialized);
#endif
		CORE_ASSERT(this->m_qpcFreq > 0);

		const i64 now = QpcNow();
		const i64 deltaCount = now - this->m_prevCounter;
		this->m_prevCounter = now;

		f64 dt = static_cast<f64>(deltaCount) / static_cast<f64>(this->m_qpcFreq);

		if(dt < 0.0) 
			dt = 0.0;
		if(dt > this->m_maxDt) 
			dt = this->m_maxDt;

		return dt;
	}

}