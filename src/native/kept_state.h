/*
 * What a suspended game's file holds of this port, beside the game's memory:
 * the state each owner keeps on the host for the game. The same function of an
 * owner writes it and reads it back, so the two cannot differ.
 *
 * Plain values that live in file scope are named once, where they are defined:
 *
 *   static uint32_t g_base, g_size;
 *   X2_KEEP(g_base, g_size);
 *
 * What an owner keeps in containers has a function that writes and reads it:
 *
 *   static void slots_state(kept::Stream &stream) { ... }
 *   X2_KEEP_BY(slots_state);
 *
 * Anything that names a host object (a file, a picture, a thread) has a place
 * in the order suspended_image.cpp calls: kept_objects.h.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

struct X86pCpu;

namespace x2::kept {

/* The state cannot be written or made again; the words are for the player. */
struct Error : std::runtime_error {
  using std::runtime_error::runtime_error;
};

class Stream {
public:
  /* Writes. */
  Stream() = default;
  /* Reads what another one wrote. */
  explicit Stream(std::vector<std::byte> bytes)
      : bytes_(std::move(bytes)), loading_(true) {}

  bool loading() const { return loading_; }

  void raw(void *at, std::size_t size) {
    if (!loading_) {
      const auto *from = static_cast<const std::byte *>(at);
      bytes_.insert(bytes_.end(), from, from + size);
      return;
    }
    if (size > bytes_.size() - at_) {
      throw Error("The suspended game's file ends too early.");
    }
    if (size != 0) {
      std::memcpy(at, bytes_.data() + at_, size);
    }
    at_ += size;
  }

  template <class T> void value(T &plain) {
    static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>);
    raw(&plain, sizeof plain);
  }

  void text(std::string &text) {
    auto size = static_cast<std::uint32_t>(text.size());
    count(size);
    text.resize(size);
    raw(text.data(), size);
  }

  template <class T> void list(std::vector<T> &items) {
    static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>);
    auto size = static_cast<std::uint32_t>(items.size());
    count(size, sizeof(T));
    items.resize(size);
    raw(items.data(), size * sizeof(T));
  }

  /* A number of things of `each` bytes at least, refused when the rest of the
     file cannot hold them. */
  void count(std::uint32_t &number, std::size_t each = 1u) {
    value(number);
    if (loading_ && number > (bytes_.size() - at_) / each) {
      throw Error("The suspended game's file is damaged.");
    }
  }

  std::vector<std::byte> take() { return std::move(bytes_); }
  bool at_end() const { return at_ == bytes_.size(); }

private:
  std::vector<std::byte> bytes_;
  std::size_t at_ = 0;
  bool loading_ = false;
};

/* The plain values of one X2_KEEP. */
class Values {
public:
  template <class... T>
  Values(const char *file, const char *names, T &...value)
      : name_(std::string(file) + ": " + names), next_(first_) {
    static_assert(((std::is_trivially_copyable_v<T> &&
                    !std::is_pointer_v<std::remove_all_extents_t<T>>) &&
                   ...),
                  "a value that names a host object is not a plain one");
    (spans_.push_back(std::as_writable_bytes(std::span(&value, 1))), ...);
    first_ = this;
  }

  /* Every value of the program, written or read back. */
  static void all(Stream &stream) {
    std::map<std::string, const Values *> here;
    for (const Values *v = first_; v != nullptr; v = v->next_) {
      here[v->name_] = v;
    }
    auto count = static_cast<std::uint32_t>(here.size());
    stream.count(count);
    if (count != here.size()) {
      throw Error("Another version of the game was suspended.");
    }
    for (const auto &[name, values] : here) {
      std::string read = name;
      stream.text(read);
      std::uint32_t size = values->size();
      stream.value(size);
      if (read != name || size != values->size()) {
        throw Error("Another version of the game was suspended.");
      }
      for (const std::span<std::byte> span : values->spans_) {
        stream.raw(span.data(), span.size());
      }
    }
  }

private:
  std::uint32_t size() const {
    std::size_t sum = 0;
    for (const std::span<std::byte> span : spans_) {
      sum += span.size();
    }
    return static_cast<std::uint32_t>(sum);
  }

  std::string name_;
  std::vector<std::span<std::byte>> spans_;
  const Values *next_;
  static inline const Values *first_ = nullptr;
};

/* The functions of X2_KEEP_BY. They run after the values, in no order. */
class Functions {
public:
  using State = void (*)(Stream &);

  Functions(const char *file, const char *name, State state)
      : name_(std::string(file) + ": " + name), state_(state), next_(first_) {
    first_ = this;
  }

  static void all(Stream &stream) {
    std::map<std::string, State> here;
    for (const Functions *f = first_; f != nullptr; f = f->next_) {
      here[f->name_] = f->state_;
    }
    for (const auto &[name, state] : here) {
      std::string read = name;
      stream.text(read);
      if (read != name) {
        throw Error("Another version of the game was suspended.");
      }
      state(stream);
    }
  }

private:
  std::string name_;
  State state_;
  const Functions *next_;
  static inline const Functions *first_ = nullptr;
};

/* The functions of X2_PUT_AWAY, called before anything is written. */
class PutAway {
public:
  using Step = void (*)(const X86pCpu &);

  explicit PutAway(Step step) : step_(step), next_(first_) { first_ = this; }

  static void all(const X86pCpu &cpu) {
    for (const PutAway *p = first_; p != nullptr; p = p->next_) {
      p->step_(cpu);
    }
  }

private:
  Step step_;
  const PutAway *next_;
  static inline const PutAway *first_ = nullptr;
};

} // namespace x2::kept

#define X2_KEEP_JOIN_(a, b) a##b
#define X2_KEEP_NAME_(line) X2_KEEP_JOIN_(x2_kept_values_, line)
#define X2_KEEP(...)                                                           \
  static const ::x2::kept::Values X2_KEEP_NAME_(__LINE__)(                     \
      __FILE_NAME__, #__VA_ARGS__, __VA_ARGS__)
/* `function(cpu)` gives the game's objects back that its owner makes again when
   it next needs them, so that neither process holds any. */
#define X2_PUT_AWAY(function)                                                  \
  static const ::x2::kept::PutAway X2_KEEP_NAME_(__LINE__)(function)
#define X2_KEEP_BY(function)                                                   \
  static const ::x2::kept::Functions X2_KEEP_NAME_(__LINE__)(                  \
      __FILE_NAME__, #function, function)
