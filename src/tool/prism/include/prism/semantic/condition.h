// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef PRISM_SEMANTIC_CONDITION_H_
#define PRISM_SEMANTIC_CONDITION_H_

namespace prism {
// Each node can be negated. Keep chains of && or || in source order so
// evaluation can short-circuit without nesting once per operator.
enum class ConditionKind { Comparison, All, Any };
}  // namespace prism

#endif  // PRISM_SEMANTIC_CONDITION_H_
