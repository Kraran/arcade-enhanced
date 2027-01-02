// What a copy of a board must not copy (Board::copy_from): its chips' wires
// (the functions they read and write the board through) and their places in
// its own ROM. Assigning one of these leaves it as it is.
#pragma once

#include <memory>
#include <utility>

namespace ae {

template <class T>
struct Kept : T {
    Kept(T t) : T(std::move(t)) {}
    Kept(const Kept&) = default;
    Kept& operator=(const Kept&) { return *this; }
};

template <class T>
class KeptPointer {
public:
    KeptPointer(T* p = nullptr) : p_(p) {}
    KeptPointer(const KeptPointer&) = default;
    KeptPointer& operator=(const KeptPointer&) { return *this; }
    void set(T* p) { p_ = p; }
    operator T*() const { return p_; }

private:
    T* p_;
};

// A part held by pointer, made once: assigning copies the part itself.
template <class T>
class OwnedPart {
public:
    OwnedPart() = default;
    OwnedPart& operator=(std::unique_ptr<T> p) {
        p_ = std::move(p);
        return *this;
    }
    OwnedPart& operator=(const OwnedPart& o) {
        *p_ = *o.p_;
        return *this;
    }
    OwnedPart(std::unique_ptr<T> p) : p_(std::move(p)) {}
    T& operator*() const { return *p_; }
    T* operator->() const { return p_.get(); }
    T* get() const { return p_.get(); }

private:
    std::unique_ptr<T> p_;
};

} // namespace ae
