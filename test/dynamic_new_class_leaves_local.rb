# A class held in a local reaches `k.new(v)` by each of these ways, and its
# initialize takes what it is given there. One class for each way, and a local of
# its own: one name the cases shared would be one local to the analysis.
MK = ->(c) { c.new("s") }

# a local copied to another
class A1
  def initialize(n) = @n = n
  def n = @n
end
p A1.new(1).n + 1
k1 = A1; j1 = k1
p MK.call(j1).n

# a write read as a value
class A2
  def initialize(n) = @n = n
  def n = @n
end
p A2.new(2).n + 1
k2 = nil
j2 = (k2 = A2)
p MK.call(j2).n

# `||=`
class A3
  def initialize(n) = @n = n
  def n = @n
end
p A3.new(3).n + 1
k3 = nil
k3 ||= A3
p MK.call(k3).n

# a conditional
class A4
  def initialize(n) = @n = n
  def n = @n
end
p A4.new(4).n + 1
k4 = ARGV.empty? ? A4 : nil
p k4.new("s").n

# a logic operator
class A5
  def initialize(n) = @n = n
  def n = @n
end
p A5.new(5).n + 1
k5 = A5 && A5
p MK.call(k5).n

# a rescue modifier
class A6
  def initialize(n) = @n = n
  def n = @n
end
p A6.new(6).n + 1
k6 = (A6 rescue nil)
p MK.call(k6).n

# a method's answer
class A7
  def initialize(n) = @n = n
  def n = @n
end
p A7.new(7).n + 1
def m7(o) = (t7 = A7; t7)
p MK.call(m7(1)).n

# a `return`
class A8
  def initialize(n) = @n = n
  def n = @n
end
p A8.new(8).n + 1
def r8(o)
  t8 = A8
  return t8
end
p MK.call(r8(1)).n

# a block's answer
class A9
  def initialize(n) = @n = n
  def n = @n
end
p A9.new(9).n + 1
r = [1].map { |x| t9 = A9; t9 }
p MK.call(r[0]).n

# an Enumerator's block, whose value `yield` answers
class A10
  def initialize(n) = @n = n
  def n = @n
end
p A10.new(10).n + 1
e = Enumerator.new { |y| $r10 = y.yield(1) }
e.each { |x| t10 = A10 }
p MK.call($r10).n

# a Hash's shorthand
class A11
  def initialize(n) = @n = n
  def n = @n
end
p A11.new(11).n + 1
k11 = A11
h = {k11:}
p MK.call(h[:k11]).n

# a multiple assignment
class A12
  def initialize(n) = @n = n
  def n = @n
end
p A12.new(12).n + 1
k12 = A12
z, w = k12, 1
p MK.call(z).n

# a lambda
class A13
  def initialize(n) = @n = n
  def n = @n
end
p A13.new(13).n + 1
k13 = A13
l = -> { k13 }
p MK.call(l.call).n

# an ensure
class A14
  def initialize(n) = @n = n
  def n = @n
end
p A14.new(14).n + 1
begin
  1
ensure
  k14 = A14
end
p MK.call(k14).n

# a `case` in a value position
class A15
  def initialize(n) = @n = n
  def n = @n
end
p A15.new(15).n + 1
v = case 1 when 1 then A15 end
p MK.call(v).n

# a method of the class's own that builds
class A16
  def initialize(n) = @n = n
  def n = @n
end
p A16.new(16).n + 1
class A16; def self.mk(v) = new(v); end
k16 = A16
p k16.mk("s").n

# an anonymous record or class, which no constant names, built through its local
p1 = Struct.new(:a)
p p1.new(1).a, MK.call(p1).a
made = [1, 2].map { |i| Class.new { def initialize(n) = @n = n; def n = @n } }
p made[0].new(1).n, made[1].new("s").n
