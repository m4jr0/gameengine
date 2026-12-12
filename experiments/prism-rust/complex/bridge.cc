#include "complex.generated.h"
#include "comet/core/memory/allocator/system_allocator.h"
#include <type_traits>
#include <new>

static_assert(std::is_same_v<comet::tchar, char>);
namespace {
comet::memory::SystemAllocator allocator;
struct AllocatorScope {
  AllocatorScope() { comet::AttachTStringAllocator(&allocator); }
  ~AllocatorScope() { comet::DetachTStringAllocator(); }
};
probe::Data& data(void* p) { return *static_cast<probe::Data*>(p); }
constexpr comet::usize limit = 65536;
}
extern "C" {
void* complex_new() {
  AllocatorScope scope;
  auto* p = new (std::nothrow) probe::Data{};
  if (p) {
    p->entity = comet::entity::kInvalidEntityId;
    p->weights = comet::Array<comet::f32>{&allocator};
  }
  return p;
}
void complex_drop(void* p) { AllocatorScope scope; delete static_cast<probe::Data*>(p); }
comet::u64 get_entity(void* p) { return data(p).entity; }
void set_entity(void* p, comet::u64 v) { data(p).entity = v; }
comet::usize len_name(void* p) { return data(p).name.GetLength(); }
int get_name(void* p, unsigned char* dst, comet::usize n) {
  if (n != len_name(p)) return 0;
  for (comet::usize i=0; i<n; ++i) dst[i] = static_cast<unsigned char>(data(p).name[i]);
  return 1;
}
int set_name(void* p, const unsigned char* src, comet::usize n) {
  if (n > limit) return 0;
  AllocatorScope scope;
  data(p).name = comet::TString{reinterpret_cast<const char*>(src), n};
  return 1;
}
comet::usize len_weights(void* p) { return data(p).weights.GetSize(); }
int get_weights(void* p, float* dst, comet::usize n) {
  if (n != len_weights(p)) return 0;
  for (comet::usize i=0; i<n; ++i) dst[i] = data(p).weights[i];
  return 1;
}
int set_weights(void* p, const float* src, comet::usize n) {
  if (n > limit) return 0;
  data(p).weights.Resize(n);
  for (comet::usize i=0; i<n; ++i) data(p).weights[i] = src[i];
  return 1;
}
int at_weights(void* p, comet::usize i, float* dst) {
  auto& a = data(p).weights;
  if (i >= a.GetSize()) return 0;
  *dst = a[i];
  return 1;
}
int put_weights(void* p, comet::usize i, float v) {
  auto& a = data(p).weights;
  if (i >= a.GetSize()) return 0;
  a[i] = v;
  return 1;
}
int push_weights(void* p, float v) {
  auto& a = data(p).weights;
  if (a.GetSize() >= limit) return 0;
  a.PushLast(v);
  return 1;
}
int pop_weights(void* p, float* dst) {
  auto& a = data(p).weights;
  if (a.IsEmpty()) return 0;
  *dst = a.TakeLast();
  return 1;
}
int complex_verify(void* p) {
  auto& d = data(p);
  return d.entity == 42 && d.name == "final native name longer than SSO" &&
    d.weights.GetSize() == 3 && d.weights[0] == 1.0f &&
    d.weights[1] == 2.0f && d.weights[2] == 3.0f;
}
}
