# A value read out of a pair a Hash's iteration or zip answers, or handed
# on by a program's to_ary or to_hash, may be any of the classes it was
# built from: a poly call on it runs the method of the object's class.

class Model
  def initialize(w) = @w = w
  def score(x) = x * @w
end

class A < Model
  def score(x) = x + 100
end

class C < Model
  def score(x) = x + 300
end

class Pt
  def initialize(m) = @m = m
  def to_ary = [@m, 1]
end

class Th
  def initialize(m) = @m = m
  def to_hash = { m: @m }
end

# a Hash pair max_by answers, by last
x1 = { 1 => C.new(2) }.max_by { |_, v| v.score(0) }.last
s = 0
[A.new(1), x1].each { |m| s += m.score(3) }
p s

# a Hash pair min_by answers, by first
x2 = { C.new(2) => 1 }.min_by { |k, _| 1 }.first
s = 0
[A.new(1), x2].each { |m| s += m.score(3) }
p s

# the last pair of a Hash to_a
x3 = { 1 => C.new(2) }.to_a.last.last
s = 0
[A.new(1), x3].each { |m| s += m.score(3) }
p s

# a sort_by pair
x4 = { 2 => C.new(2), 1 => C.new(3) }.sort_by { |k, _| k }.last.last
s = 0
[A.new(1), x4].each { |m| s += m.score(3) }
p s

# a zip pair
x5 = [1].zip([C.new(2)]).last.last
s = 0
[A.new(1), x5].each { |m| s += m.score(3) }
p s

# a pair read by at
x6 = { 1 => C.new(2) }.max_by { 1 }.at(1)
s = 0
[A.new(1), x6].each { |m| s += m.score(3) }
p s

# a pair read by dig
x7 = { 1 => C.new(2) }.max_by { 1 }.dig(1)
s = 0
[A.new(1), x7].each { |m| s += m.score(3) }
p s

# a run of a pair
x8 = { 1 => C.new(2) }.max_by { 1 }.last(1)[0]
s = 0
[A.new(1), x8].each { |m| s += m.score(3) }
p s

# a pair read by fetch
x9 = { 1 => C.new(2) }.max_by { 1 }.fetch(1)
s = 0
[A.new(1), x9].each { |m| s += m.score(3) }
p s

# a pair reversed
x10 = { 1 => C.new(2) }.find { true }.reverse[0]
s = 0
[A.new(1), x10].each { |m| s += m.score(3) }
p s

# a pair an Enumerator hands on
x11 = { 1 => C.new(2) }.each.next.last
s = 0
[A.new(1), x11].each { |m| s += m.score(3) }
p s

# a block spreading what to_ary answers
x12 = [Pt.new(C.new(2))].each { |a, _b| break a }
s = 0
[A.new(1), x12].each { |m| s += m.score(3) }
p s

# a keyword a to_hash fills
def kw_m13(m:) = m
x13 = kw_m13(**Th.new(C.new(2)))
s = 0
[A.new(1), x13].each { |m| s += m.score(3) }
p s

# a keyword rest a to_hash fills
def kw_rest14(**o) = o[:m]
x14 = kw_rest14(**Th.new(C.new(2)))
s = 0
[A.new(1), x14].each { |m| s += m.score(3) }
p s
