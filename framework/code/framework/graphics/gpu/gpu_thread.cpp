// ----------------------------------------------------------------
// File: gpu_thread.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include "gpu_context.h"
#include "gpu_thread.h"
#if defined(F_PLATFORM_OSX)
#include <pthread.h>
#include <cstdlib>
#endif

// ----------------------------------------------------------------
// Function:	~FGpuThread
// Description:	N/A
// ----------------------------------------------------------------
FGpuThread::~FGpuThread()
{
	Terminate();
}

// ----------------------------------------------------------------
// Function:	VirtualEntry
// Description:	N/A
// ----------------------------------------------------------------
void FGpuThread::VirtualEntry()
{
	LSubmitInfo SubmitInfo;
	FGpuContext* pActiveContext = nullptr;

	SubmitInfo.m_pContext = nullptr;
	SubmitInfo.m_pCommandBufferDesc = nullptr;

	while (true)
	{
		// Get next submit or wait until available
		m_QueueMutex.Lock();

		while (!IsTerminating() && !m_Queue.Pop(SubmitInfo))
		{
			// Signal that the queue is empty
			m_bQueueEmpty = true;
			m_QueueEmpty.Signal();

			// Wait until queue is non-empty again
			m_QueueNotEmpty.Wait(m_QueueMutex);
		}

		m_QueueMutex.Unlock();

		// Exit if terminating
		if (IsTerminating())
		{
			if (pActiveContext)
			{
				pActiveContext->Deactivate();
				pActiveContext = nullptr;
			}
			break;
		}

		// Check for null context which is used for deactivating the active context
		if (SubmitInfo.m_pContext == nullptr)
		{
			if (pActiveContext)
			{
				pActiveContext->Deactivate();
				pActiveContext = nullptr;
			}
			continue;
		}

		// Switch context
		if (pActiveContext != SubmitInfo.m_pContext)
		{
			pActiveContext = SubmitInfo.m_pContext;
			pActiveContext->Activate();
		}

		// Dispatch commands
		pActiveContext->Dispatch(*SubmitInfo.m_pCommandBufferDesc);
	}
}

// ----------------------------------------------------------------
// Function:	Create
// Description:	N/A
// ----------------------------------------------------------------
void FGpuThread::Create()
{
#if defined(F_PLATFORM_OSX)
	// AAMP_DARWIN_SYNC_GPU: Cocoa presentation must run on the main thread.
	return;
#endif
	FThread::Create("GPU Dispatch");
}

// ----------------------------------------------------------------
// Function:	Submit
// Description:	N/A
// ----------------------------------------------------------------
void FGpuThread::Submit(FGpuContext* pContext, FGpuCommandBufferDesc* pCommandBufferDesc)
{
#if defined(F_PLATFORM_OSX)
	if (!pthread_main_np()) std::abort();
	if (pContext && pCommandBufferDesc)
	{
		pContext->Activate();
		pContext->Dispatch(*pCommandBufferDesc);
		pContext->Deactivate();
	}
	return;
#endif
	F_ASSERT(!IsTerminating());
	F_ASSERT((pContext && pCommandBufferDesc) || (!pContext && !pCommandBufferDesc));

	LSubmitInfo SubmitInfo;
	SubmitInfo.m_pContext = pContext;
	SubmitInfo.m_pCommandBufferDesc = pCommandBufferDesc;

	m_QueueMutex.Lock();
	m_bQueueEmpty = false;
	m_Queue.Push(SubmitInfo);
	m_QueueNotEmpty.Signal();
	m_QueueMutex.Unlock();
}

// ----------------------------------------------------------------
// Function:	Wait
// Description:	N/A
// ----------------------------------------------------------------
void FGpuThread::Wait()
{
#if defined(F_PLATFORM_OSX)
	return;
#endif
	m_QueueMutex.Lock();

	// Loops since a spurious wakeup can return before the queue is empty
	while (!m_bQueueEmpty)
		m_QueueEmpty.Wait(m_QueueMutex);

	m_QueueMutex.Unlock();
}

// ----------------------------------------------------------------
// Function:	Terminate
// Description:	N/A
// ----------------------------------------------------------------
void FGpuThread::Terminate()
{
#if defined(F_PLATFORM_OSX)
	return;
#endif
	FThread::Terminate(false);

	// Wake thread
	m_QueueMutex.Lock();
	m_QueueNotEmpty.Signal();
	m_QueueMutex.Unlock();

	FThread::Wait();
}
