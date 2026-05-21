// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_CORE_JOB_WORKER_CONTEXT_H_
#define COMET_CORE_JOB_WORKER_CONTEXT_H_

#include "comet/core/essentials.h"
#include "comet/core/job/worker.h"

namespace comet {
namespace job {
namespace internal {
void AttachWorker(Worker* worker);
void DetachWorker();

void AttachFiberWorker(FiberWorker*);
void DetachFiberWorker();

void AttachIOWorker(IOWorker*);
void DetachIOWorker();
}  // namespace internal

bool IsWorkerAttached();
bool IsFiberWorker();
bool IsIOWorker();

WorkerId GetWorkerId();
WorkerId GetWorkerTypeIndex();
WorkerTag GetWorkerTag();
Worker& GetWorker();

usize GetCurrentWorkerCount();
usize GetCurrentFiberWorkerCount();
usize GetCurrentIOWorkerCount();
}  // namespace job
}  // namespace comet

#endif  // COMET_CORE_JOB_WORKER_CONTEXT_H_
