# << and >> of Integer and String redefined, on values whose class only the run tells
class Integer
  def <<(o) = 1000 + o
  def >>(o) = 2000 + o
end
class String
  def >>(o) = [self, o]
end
def v(i) = [1, [1], +"a", proc { |x| x * 2 }, 2**70, 1.5][i]
def l(a, b) = a << b
def r(a, b) = a >> b
p l(v(0), 2), l(v(1), 2), l(v(2), "b"), l(v(4), 1)
p l(v(3), proc { |x| x + 1 }).call(5)
p r(v(0), 1), r(v(2), 1), r(v(4), 1)
p((l(v(5), 1) rescue $!.message))
p((r(v(5), 1) rescue $!.message))
p 1 << 2, 8 >> 1

# runtime-counted arguments (**{} and 0/2 args) on builtin << in default arm
empty_kw = { k: 1 }; empty_kw.clear
nonempty_kw = { k: 1 }
one_str = []; one_str << "z"
[1, [1], +"a", "frozen".freeze, proc { |x| x + 1 }, 1.5].each do |x|
  p((x.send(:<<, **empty_kw) rescue [$!.class, $!.message]))
  p((x.send(:<<, **empty_kw, **empty_kw) rescue [$!.class, $!.message]))
  p((x.send(:<<, 1, 2) rescue [$!.class, $!.message]))
end
[+"a", 1.5].each do |x|
  p((x.send(:<<, **nonempty_kw) rescue [$!.class, $!.message]))
  p((x.send(:<<, *one_str) rescue [$!.class, $!.message]))
end

# SizedQueue (1..2 arity + non_block), Queue, File::Stat, and non-poly user return beside builtin <<
class ShlIntBox
  def <<(*a) = 42
end
s_mut = +"a"
[ShlIntBox.new, s_mut].each { |x| p x.send(:<<, "b", **empty_kw) }
p s_mut
sq = SizedQueue.new(1)
q = Queue.new
[sq, q].each do |x|
  p((x.send(:<<) rescue [$!.class, $!.message]))
  p((x.send(:<<, **empty_kw) rescue [$!.class, $!.message]))
  p((x.send(:<<, **empty_kw, **empty_kw) rescue [$!.class, $!.message]))
  p((x.send(:<<, 1, false, 3) rescue [$!.class, $!.message]))
end
sq << 1
[sq, q].each do |x|
  p((x.send(:<<, 2, true) rescue [$!.class, $!.message]))
end
st = File.stat(__FILE__)
[st, +"x"].each do |x|
  p((x << "" rescue [$!.class, $!.message]))
  p((x.send(:<<, **empty_kw) rescue [$!.class, $!.message]))
end
