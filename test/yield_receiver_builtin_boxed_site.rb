# A builtin on yield's answer, where one block answers a plain kind and
# another a value that may be another kind or nil: the boxed site's call is
# typed as the boxed receiver's own dispatch answers it.
def succ_of = yield.succ
p succ_of { 5 }
p succ_of { ARGV.empty? ? "az" : [] }

def slice_of = yield.slice!(1, 2)
p slice_of { +"abc" }
p slice_of { ["b", "a"] if ARGV.empty? }

def sort_of = yield.sort!
p sort_of { [3, 1, 2] }
p sort_of { ["b", "a"] if ARGV.empty? }

def last_of = yield.reverse.first
p last_of { [3, 1, 2] }
p last_of { "ab".chars if ARGV.empty? }

def uniq_of = yield.uniq
p uniq_of { [3, 3, 2] }
p uniq_of { ARGV.empty? ? ["b", "b"] : 5 }

def first_of = yield.first
p first_of { [3, 3, 2] }
p first_of { ARGV.empty? ? ["q"] : nil }

def abs_of = yield.abs
p abs_of { -4 }
p abs_of { ARGV.empty? ? -2.5 : "x" }

def size_of = yield.size
p size_of { [3, 3, 2] }
p size_of { ARGV.empty? ? "abcd" : [1] }

def up_of = yield.upcase
p up_of { "ab" }
p up_of { ARGV.empty? ? :cd : "x" }
