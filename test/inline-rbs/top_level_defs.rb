# Signatures on methods defined at the top level: each applies as the same
# signature on Object in a --rbs file does.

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

#: (Integer) -> Integer
def inc(n) = n + 1

#: (Array[Integer]) -> Integer
def total(xs)
  xs.sum
end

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
p inc(w), total([1, 2, w]), area(2, 3)
p bare(v), bare(w)
p Caller.new.go(v)
