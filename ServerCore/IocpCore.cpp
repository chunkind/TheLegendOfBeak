#include "pch.h"
#include "IocpCore.h"
#include "IocpEvent.h"


/*--------------
	IocpCore
---------------*/

IocpCore::IocpCore()
{
	_iocpHandle = ::CreateIoCompletionPort(INVALID_HANDLE_VALUE, 0, 0, 0);
	assert(_iocpHandle != INVALID_HANDLE_VALUE);
}

IocpCore::~IocpCore()
{
	::CloseHandle(_iocpHandle);
}

bool IocpCore::Register(IocpObjectRef iocpObject)
{
	return ::CreateIoCompletionPort(iocpObject->GetHandle(), _iocpHandle, /*key*/0, 0);
}

void IocpCore::BeginIo(IocpEvent& event, IocpObjectRef owner)
{
	assert(!event.owner);
	event.Init();
	event.owner = std::move(owner);
	++_pending;
}

void IocpCore::CancelIo(IocpEvent& event)
{
	// Only for calls that failed immediately and will not post a completion.
	assert(event.owner);
	event.owner.reset();
	--_pending;
}

void IocpCore::Drain()
{
	// Called by the sole dispatch thread after closing the service sockets.
	while (_pending.load() > 0)
	{
		if (!Dispatch())
			break;
	}
}

bool IocpCore::Dispatch(uint32 timeoutMs)
{
	DWORD numOfBytes = 0;
	ULONG_PTR key = 0;
	IocpEvent* iocpEvent = nullptr;

	const BOOL success = ::GetQueuedCompletionStatus(_iocpHandle, &numOfBytes, &key,
		reinterpret_cast<LPOVERLAPPED*>(&iocpEvent), timeoutMs);
	if (!iocpEvent)
		return false;

	// Keep the owner alive through the callback, even on cancellation or failure.
	IocpObjectRef iocpObject = std::move(iocpEvent->owner);
	--_pending;
	iocpObject->Dispatch(iocpEvent, success ? static_cast<int32>(numOfBytes) : SOCKET_ERROR);
	return true;
}
