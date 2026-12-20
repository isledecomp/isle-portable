#ifndef SLOT_REF_TRACKER_H
#define SLOT_REF_TRACKER_H

#include <algorithm>
#include <stddef.h>
#include <vector>

// CRTP mixin: tracks pointers-to-pointers (slot addresses) that reference
// this object. The destructor walks the list and NULLs each slot so external
// callers won't dereference freed memory. Inherit as a second base:
//   class LegoROI : public ROI, public SlotRefTracker<LegoROI> { ... };
template <typename T>
class SlotRefTracker {
public:
	// Exposes the tracker's parameter type so SlotPtr can auto-deduce
	// the right cast target. Subclasses inherit this typedef.
	using SlotType = T;

	SlotRefTracker() = default;
	SlotRefTracker(const SlotRefTracker&) = delete;
	SlotRefTracker& operator=(const SlotRefTracker&) = delete;

	void RegisterSlotRef(T** p_slot) { m_slotRefs.push_back(p_slot); }

	void UnregisterSlotRef(T** p_slot)
	{
		typename std::vector<T**>::iterator it = std::find(m_slotRefs.begin(), m_slotRefs.end(), p_slot);
		if (it != m_slotRefs.end()) {
			m_slotRefs.erase(it);
		}
	}

protected:
	// Protected non-virtual: only destructible via a derived class.
	// Fires automatically during the derived destructor chain.
	~SlotRefTracker()
	{
		for (T** slot : m_slotRefs) {
			*slot = NULL;
		}
	}

private:
	std::vector<T**> m_slotRefs;
};

template <typename T, typename N>
void RegisterSlotRefs(T** p_slots, N p_count)
{
	for (N i = 0; i < p_count; i++) {
		if (p_slots[i]) {
			p_slots[i]->RegisterSlotRef(&p_slots[i]);
		}
	}
}

template <typename T, typename N>
void UnregisterSlotRefs(T** p_slots, N p_count)
{
	for (N i = 0; i < p_count; i++) {
		if (p_slots[i]) {
			p_slots[i]->UnregisterSlotRef(&p_slots[i]);
		}
	}
}

// Pointer member that registers itself with its referent's SlotRefTracker
// base, so it is auto-NULL'd when the referent is destroyed. Assigning a new
// value unregisters from the previous referent first.
//
// T may be the tracker's type or a subclass (single inheritance assumed —
// the reinterpret_cast on &m_ptr relies on T and T::SlotType having identical
// pointer representations).
template <typename T>
class SlotPtr {
public:
	SlotPtr() : m_ptr(NULL) {}
	SlotPtr(const SlotPtr&) = delete;
	~SlotPtr() { Bind(NULL); }

	SlotPtr& operator=(const SlotPtr& p_other)
	{
		Bind(p_other.m_ptr);
		return *this;
	}

	SlotPtr& operator=(T* p_ptr)
	{
		Bind(p_ptr);
		return *this;
	}

	operator T*() const { return m_ptr; }
	T* operator->() const { return m_ptr; }

private:
	void Bind(T* p_ptr)
	{
		using TBase = typename T::SlotType;

		if (m_ptr) {
			m_ptr->UnregisterSlotRef(reinterpret_cast<TBase**>(&m_ptr));
		}

		m_ptr = p_ptr;

		if (m_ptr) {
			m_ptr->RegisterSlotRef(reinterpret_cast<TBase**>(&m_ptr));
		}
	}

	T* m_ptr;
};

#endif // SLOT_REF_TRACKER_H
