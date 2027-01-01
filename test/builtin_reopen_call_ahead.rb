# A call in a method, a block or a lambda that runs ahead of the reopening that adds the method to a builtin class
# raises NoMethodError, and runs the method once the reopening has run.
def try
  yield
rescue NoMethodError => e
  e.message
end

def str(x) = x.added_s(1)
def int(x) = x.added_i(1)
def flt(x) = x.added_f
def num(x) = x.added_n(1)
def ary(x) = x.added_a
def hsh(x) = x.added_h
def sym(x) = x.added_y
def rng(x) = x.added_r
def tru(x) = x.added_t
def exc(x) = x.added_e(1)
def nul(x) = x.added_z(1)
def ints(x) = x.added_b { |y| y + 1 }
def strs(x) = x.added_c { |y| y * 2 }
def safe(x) = x&.added_s(2)
def sent(x) = x.send(:added_s, 3)
LAM = -> { "lam".added_s(4) }
RND = Random.new(1)
ROLL = proc { RND.added_d(1, 2) }

class Caller
  def go(x) = x.added_k(2, k: 3)
  def self.go(x) = x.added_k(4)
end

def all
  p try { str("a") }
  p try { int(3) }
  p try { flt(2.5) }
  p try { num(4) }
  p try { num(1.5) }
  p try { ary([1, 2]) }
  p try { hsh({ a: 1 }) }
  p try { sym(:a) }
  p try { rng(1..3) }
  p try { tru(true) }
  p try { exc(ArgumentError.new("q")) }
  p try { nul(nil) }
  p try { nul("s") }
  p try { ints(7) }
  p try { strs("s") }
  p try { safe("b") }
  p try { safe(nil) }
  p try { sent("c") }
  p try { LAM.call }
  p try { ROLL.call }
  p try { Caller.new.go("k") }
  p try { Caller.go("k") }
end

all

class String
  def added_s(a) = [self, a]
  def added_c = yield(self)
  def added_k(n, k: 1) = self * n * k
end
class Integer
  def added_i(a) = self + a
  def added_b = yield(self)
end
class Float
  def added_f = self * 2
end
class Numeric
  def added_n(a) = [self, a]
end
class Array
  def added_a = size
end
class Hash
  def added_h = keys
end
class Symbol
  def added_y = to_s
end
class Range
  def added_r = sum
end
class TrueClass
  def added_t = 1
end
class StandardError
  def added_e(a) = [message, a]
end
class NilClass
  def added_z(a) = a
end
class Random
  def added_d(*r) = r
end

all
