# Inline RBS above a def at the top level: the signature applies, and the
# program prints what CRuby prints.

# @rbs s: String
def twice(s)
  s + s
end

#: (String) -> String
def thrice(s)
  s + s + s
end

#: (String, ?Integer) -> String
def rep(s, k = 2)
  s * k
end

#: (Array[Integer]) -> Integer
def total(xs) = xs.sum

def area(w, h) #: Integer
  w * h
end

def bare(s)
  s + s
end

class Caller
  def go(v) = thrice(v)
end

v = [1, "ab"][1]
w = [1, "ab"][0]
p twice(v), thrice(v), rep(v), rep(v, 3)
p total([1, 2, w]), area(2, 3)
p bare(v), bare(w)
p Caller.new.go(v)
p twice("a").frozen?, thrice("x" * 3).size
