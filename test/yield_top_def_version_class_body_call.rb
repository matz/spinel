# A yielding top-level method called with a block from a class body, with a
# later version under a condition the run decides.
def t = yield
class P
  t { 1 } if ARGV.size > 99
  p(t { 5 })
end
(def t() = 2) if ARGV.size > 99
p 3
def w(x) = yield(x) * 2
class Q
  p(w(4) { |v| v + 1 })
end
(def w(x) = x) if ARGV.size > 99
class R
  p(w(6) { |v| v })
end
def helper = yield + 1
def outer = helper { 10 }
class S
  p outer
end
