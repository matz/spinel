# An attribute's writer sent another count than one raises ArgumentError on a boxed receiver too, once its arguments ran
class A
  attr_accessor :w
  def two = self.send(:w=, 3, 4)
  def none = self.send(:w=)
end
class B < A
  def w=(a, b = 0)
    @w = a + b
  end
end
class D
  attr_accessor :w, :q
end
S = Struct.new(:q)
def try = (yield rescue [$!.class, $!.message])
p try { A.new.two }, try { A.new.none }, try { B.new.two }, try { B.new.none }
[A.new, B.new, D.new, 5].each do |o|
  p try { o.send(:w=, (puts "x"; 1), (puts "y"; 2)) }
  p try { o.send(:w=, 1, k: 1) }
  try { o.send(:w=, 3, 4); puts "taken" }
end
# no class defines the name
[D.new, S.new(1), 5].each { |o| p try { o.send(:q=, 1, 2) }, try { o.public_send(:q=) } }

# trailing splats on a boxed or base-typed receiver: empty splat stores, non-empty raises
class SubBase
end
class SubWriter < SubBase
  attr_accessor :z
end
empty = [1]; empty.pop
extra = []; extra << 2
extra2 = []; extra2 << 2 << 3
d = D.new
s = S.new(1)
[d, s, 5].each do |o|
  p try { o.public_send(:q=, 10, *empty); :stored }
  p try { o.public_send(:q=, 20, *extra); :stored }
end
p [d.q, s.q]
sw = SubWriter.new
[SubBase.new, sw].each do |o|
  p try { o.public_send(:z=, 30, *empty); :stored }
  p try { o.public_send(:z=, 40, *extra); :stored }
end
p sw.z

# non-Array splats (scalar, Range, Hash, to_a), frozen Exception subclass, SizedQueue/IO, and NoMethodError#args
class ToABox
  def to_a = [7, 8]
end
class ErrWriter < StandardError
  attr_accessor :q
end
class Lim
  attr_accessor :max
end
class Log
  attr_accessor :sync
end
[d, 5].each do |o|
  p try { o.public_send(:q=, 11, *1); :stored }
  p try { o.public_send(:q=, 12, *(1..2)); :stored }
  p try { o.public_send(:q=, 13, *{ a: 1 }); :stored }
  p try { o.public_send(:q=, 14, *ToABox.new); :stored }
  p try { o.public_send(:q=, 15, *nil); :stored }
end
p d.q
begin
  [d, 5].last.public_send(:q=, 20, *extra2)
rescue NoMethodError => e
  p e.args
end
[ErrWriter.new.freeze, 5].each do |o|
  p try { o.public_send(:q=, 10, *extra); :stored }
  p try { o.public_send(:q=, 10, *empty); :stored }
end
sq = SizedQueue.new(5)
[sq, Queue.new, Lim.new].each do |o|
  p try { o.public_send(:max=, 6, *extra); :stored }
  p try { o.public_send(:max=, 6, *empty); :stored }
end
p sq.max
[$stdout, Log.new].each do |o|
  p try { o.public_send(:sync=, $stdout.sync, *extra); :stored }
end
