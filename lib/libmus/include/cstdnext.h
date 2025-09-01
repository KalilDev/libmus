#pragma once

#if defined(__cplusplus)
template<typename T>
struct __df_st  : T {
  [[gnu::always_inline]]
  inline
  __df_st(T g) : T(g) {
    // empty
  }
  [[gnu::always_inline]]
  inline
  ~__df_st() {
    T::operator()();
  }
};

#define __DEFER__(V)  __df_st const V = [&](void)->void
#elif defined(__clang__)
#define __DEFER__(V)  _Static_assert(false)
#elif defined(__GNUC__) || defined(__GNUG__)
#define __DEFER__(F, V)      \
  auto void F(int*);         \
  [[gnu::cleanup(F)]] int V; \
  auto void F(int*)
#elif defined(_MSC_VER)
#define __DEFER__(V)  _Static_assert(false)
#else
#define __DEFER__(V)  _Static_assert(false)
#endif

#define defer __DEFER(__COUNTER__)
#define __DEFER(N) __DEFER_(N)
#define __DEFER_(N) __DEFER__(__DEFER_FUNCTION_ ## N, __DEFER_VARIABLE_ ## N)