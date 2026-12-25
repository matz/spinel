# zip reads every operand, a Range too, before the first conversion, each as far as the receiver reached then.
class Rc
  def to_ary = ($range = 20..21; $sr = "x".."y"; [3])
end
$range = 10..11
$sr = "a".."b"
p [0].zip(Rc.new, $range)
$range = 10..11
p [0].zip(Rc.new, $sr, $range)
Recv = [0, 1]
class Grow
  def to_ary = (Recv << 2 if Recv.size < 3; [7, 8, 9])
end
e = Enumerator.new { |y| 5.times { |i| puts "y#{i}"; y << i } }
p Recv.zip(Grow.new, e)
Q = [0, 1]
class Gq
  def to_ary = (Q << 2 if Q.size < 3; [7, 8, 9])
end
p Q.zip([Gq.new, 1][0], [e, 1][0])
St = Struct.new(:a, :b)
p [0, 1].zip(St.new(5, 6)), [0, 1].zip([St.new(5, 6), 1][0])
Sd = Data.define(:a)
begin; p [0].zip([Sd.new(5), 1][0]); rescue TypeError => x; p x.message; end
require "set"
p [0, 1].zip(Set[3, 4], [Set[5, 6], 1][0])
class En
  include Enumerable
  def each = (yield 1; yield 2)
end
p [0, 1].zip(En.new)
class NilA
  def to_ary = nil
  def to_a = [99]
end
v = NilA.new
p v.to_a
begin; p [0].zip(v); rescue TypeError => e; p e.message; end
class OnlyA
  def to_a = [99]
end
w = OnlyA.new
p w.to_a
begin; p [0].zip(w); rescue TypeError => e; p e.message; end
