#pragma once

// The Windows CRT also defines SING as an alias for the math error code _SING.
#ifdef SING
#undef SING
#endif

#define SING(type) public:			\
	static type* GetInst()			\
	{								\
		static type mgr;			\
		return &mgr;				\
	}								\
	private:						\
		type();						\
		~type();

#define GET(type)	type::GetInst()

#define DEL(ptr)					\
	if (ptr)						\
	{								\
		delete ptr;					\
		ptr = nullptr;				\
	}

#define DT TimeMgr::GetInst()->GetDeltaTime()