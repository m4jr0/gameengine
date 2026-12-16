// Copyright 2026 m4jr0. All Rights Reserved.
// Use of this source code is governed by the MIT
// license that can be found in the LICENSE file.

#ifndef COMET_COMET_ENTITY_FACTORY_ENTITY_FACTORY_MANAGER_H_
#define COMET_COMET_ENTITY_FACTORY_ENTITY_FACTORY_MANAGER_H_

#include "comet/core/essentials.h"
#include "comet/core/memory/memory.h"
#include "comet/runtime/entity/factory/handler/entity_mesh_handler.h"
#include "comet/runtime/entity/factory/handler/entity_model_handler.h"
#include "comet/runtime/entity/factory/handler/entity_primitive_handler.h"
#include "comet/runtime/manager.h"
#include "comet/runtime/memory/memory_tag.h"

namespace comet {
namespace entity {
class EntityFactoryManager : public Manager {
 public:
  static EntityFactoryManager& Get();

  EntityFactoryManager() = default;
  EntityFactoryManager(const EntityFactoryManager&) = delete;
  EntityFactoryManager(EntityFactoryManager&&) = delete;
  EntityFactoryManager& operator=(const EntityFactoryManager&) = delete;
  EntityFactoryManager& operator=(EntityFactoryManager&&) = delete;
  ~EntityFactoryManager() override = default;

  const MeshHandler* GetMesh() const;
  const ModelHandler* GetModel() const;
  const PrimitiveHandler* GetPrimitive() const;

 protected:
  void OnInitialize() override;
  void OnShutdown() override;

 private:
  memory::UniquePtr<MeshHandler> mesh_handler_{nullptr};
  memory::UniquePtr<ModelHandler> model_handler_{nullptr};
  memory::UniquePtr<PrimitiveHandler> primitive_handler_{nullptr};
};
}  // namespace entity
}  // namespace comet

#endif  // COMET_COMET_ENTITY_FACTORY_ENTITY_FACTORY_MANAGER_H_
