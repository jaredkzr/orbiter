// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// A loop shared among a few threads kept waiting for it: for work of a
// millisecond and more within a step (starting threads for it would cost
// a good part of it).
// =======================================================================

#ifndef __PARALLEL_H
#define __PARALLEL_H

#include <cstddef>
#include <functional>

namespace parallel {
	/// fn (first, last) for all of 0..n-1 in pieces of grain, on this thread
	/// and the others, in any order; done on return. Up to grain: on this
	/// thread alone. Not to be called from within fn, and from one thread
	/// (others run the loop by themselves).
	void For (size_t n, size_t grain, const std::function<void (size_t, size_t)> &fn);
	/// While it lives, the loops of the thread it was made on run on n threads
	/// of their own: for work beside the step that will soon be needed
	class Team {
	public:
		explicit Team (unsigned n);
		~Team ();
		Team (const Team &) = delete;
		Team &operator= (const Team &) = delete;
	private:
		void *before;
	};
	/// This thread works ahead, in no hurry: it runs its loops by itself and
	/// leaves the others to the step
	void Alone ();
}

#endif // !__PARALLEL_H
