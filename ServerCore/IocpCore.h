#pragma once

/*----------------
	IocpObject
-----------------*/

class IocpObject : public enable_shared_from_this<IocpObject>
{
public:
	virtual HANDLE GetHandle() abstract;
	virtual void Dispatch(struct IocpEvent* iocpEvent, int32 numOfBytes = 0) abstract;
};

/*--------------
	IocpCore
---------------*/

class IocpCore
{
public:
	IocpCore();
	~IocpCore();

	HANDLE		GetHandle() { return _iocpHandle; }

	bool		Register(IocpObjectRef iocpObject);
	bool		Dispatch(uint32 timeoutMs = INFINITE);

	// Every submitted OVERLAPPED has one owner until completion or synchronous failure.
	void		BeginIo(IocpEvent& event, IocpObjectRef owner);
	void		CancelIo(IocpEvent& event);
	void		Drain();

private:
	HANDLE		_iocpHandle;
	atomic<int32> _pending = 0;
};