# A store through a call's answer, `mk[:x] = 1`, where the method hands out a
# Hash it builds rather than an instance variable: the key and value go into
# the Hash the method answers, of whatever kind, as CRuby stores them. A
# Hash literal (`def mk = {}`), a local holding one, and a method that a
# define_singleton_method in its own body defines again over that local
# (memoization) each take a Symbol key.

def mk = {}
mk[:x] = 1
p mk
p mk.size

def mk_local
  h = {}
  h
end
mk_local[:y] = 2
p mk_local

class A
  def self.memo
    map = {}
    define_singleton_method(:memo) { map }
    map
  end

  def self.fresh
    t = {}
    t
  end
end

A.memo[:x] = 1
A.memo[:y] = "two"
p A.memo
p A.memo[:x]
A.fresh[:z] = 3
p A.fresh

class B
  def self.table
    tbl = {}
    define_singleton_method(:table) { tbl }
    tbl
  end
end

B.table["s"] = 1
B.table[:t] = 2
p B.table
