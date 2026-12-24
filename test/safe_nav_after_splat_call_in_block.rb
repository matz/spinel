# `&.` on a call that gathers its arguments into an Array, where the call
# answers a String held by handle and stands as a yielded block's value.
def give
  p yield
end

def rest(*a) = "x"
def kws(**k) = "k"
def one(a) = a
def none = nil

class A
  attr_accessor :size
end

def fwd(o, *) = o.size(*)
def all(o, ...) = o.size(...)

A.new.size = "s"
o = A.new

give { rest&.to_s }
give { rest(1, 2)&.upcase }
give { kws&.to_s }
give { one([1, 2].sum.to_s)&.to_s }
give { fwd(o)&.to_s }
give { all(o)&.to_s }
o.size = "t"
give { fwd(o)&.to_s }
give { all(o)&.length }
v = give { rest&.to_s }
p v
