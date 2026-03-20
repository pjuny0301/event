#pragma once
#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace event {

struct link {
  std::function<void()> disconnect_{};

  link() = default;
  explicit link(std::function<void()> f) : disconnect_(std::move(f)) {}

  link(link&&) noexcept = default;
  link& operator=(link&&) noexcept = default;

  link(link const&) = delete;
  link& operator=(link const&) = delete;

  ~link() {
    if (disconnect_) disconnect_();
  }
};

struct links {
  std::vector<link> items{};

  void operator+=(link&& l) {
    items.emplace_back(std::move(l));
  }

  void clear() {
    items.clear();
  }
};

template<class>
class signal;

template<class R, class... Args>
class signal<R(Args...)> {
  using slot_t = std::function<R(Args...)>;

  struct state {
    std::vector<std::pair<std::size_t, slot_t>> slots{};
    std::size_t next_id = 1;
  };

  std::shared_ptr<state> st_ = std::make_shared<state>();

public:
  template<class F>
  link connect(F&& f) {
    static_assert(std::is_invocable_r_v<R, F&, Args...>,
                  "handler signature mismatch with signal<R(Args...)>");

    auto st = st_;
    const auto id = st->next_id++;

    st->slots.push_back({ id, slot_t(std::forward<F>(f)) });

    std::weak_ptr<state> weak = st;
    return link([weak, id] {
      if (auto s = weak.lock()) {
        auto& v = s->slots;
        v.erase(
          std::remove_if(v.begin(), v.end(),
                         [&](auto const& p) { return p.first == id; }),
          v.end()
        );
      }
    });
  }

  template<class Obj, class MemFn>
  link connect(Obj* obj, MemFn mf) {
    static_assert(std::is_member_function_pointer_v<MemFn>,
                  "mf must be a member function pointer");

    auto wrapper = [obj, mf](Args... a) -> R {
      return (obj->*mf)(std::forward<Args>(a)...);
    };

    return connect(std::move(wrapper));
  }

  void emit(Args... a) {
    auto st = st_;
    for (auto& [_, fn] : st->slots) {
      fn(std::forward<Args>(a)...);
    }
  }

  void operator()(Args... a) {
    emit(std::forward<Args>(a)...);
  }
};

template<class Sig>
using event_ = signal<Sig>;

using event_def = event_<void()>;

template<class Sig, class Obj, class MemFn>
link connect(signal<Sig>& sig, Obj* obj, MemFn mf) {
  return sig.connect(obj, mf);
}

template<class Sig, class F>
link connect(signal<Sig>& sig, F&& f) {
  return sig.connect(std::forward<F>(f));
}

template<class Links, class... Cs>
void connect_all(Links& ls, Cs&&... cs) {
  (ls += std::forward<Cs>(cs), ...);
}

} // namespace event
// wire.hpp (옵션)
#pragma once
#include <type_traits>
#include "event.hpp"

#define WIRE(sig, obj, method) \
  event::connect((sig), &(obj), &std::remove_reference_t<decltype(obj)>::method)

#define WIRE_FN(sig, obj, fnptr) \
  event::connect((sig), &(obj), (fnptr))
