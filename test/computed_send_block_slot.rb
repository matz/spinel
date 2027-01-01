# A send by a run-time name reads its receiver, its arguments and its block once, and each call it may make
# gets them as written: an Enumerator made in the receiver, keywords beside a splat, a Symbol a parameter holds.
class Conv; def self.to_proc = proc { |x| [:conv, x] }; end
class Own
  def foo(*a, **k) = [a, k, yield(1)]
  def detect(*a, **k) = [:detect, a, k, yield(2)]
  def each_slice(*a, **k) = [:slice, a, k, yield(3)]
end
class Keep
  def initialize = @kept = []
  def keep(a, &b) = (@kept << b; a)
  def one(a) = [a, yield(a)]
  def run = @kept.map { |b| b.call(-3) }
end
names = %i[map each_slice select each_with_index]
[:to_s, Conv, proc { |x| x }].each do |t|
  p [1, 2].each.send(names[0], &t)
  p [3, 4].each_with_index.send(names[2], &t)
end
empty = []
def by_name(x, n, t, *a, k: 1) = x.send(n, *a, k:, &t)
%i[foo detect each_slice].each do |n|
  p by_name(Own.new, n, :itself, 1), by_name(Own.new, n, :to_s)
  [Conv, :itself, proc { |x| -x }].each do |t|
    p Own.new.send(n, *empty, k: 1, &t), Own.new.send(n, 5, *empty, k: 2, &t)
  end
end
def symbol(x, n, t) = x.send(n, 1, &t)
p symbol(Own.new, :foo, :itself), symbol(Own.new, :detect, :succ)
k = Keep.new
def each_kept(x, n, ts) = ts.map { |t| x.send(n, 5, &t) }
p each_kept(k, :keep, [:succ, Conv, proc { |x| x * 2 }]), k.run
p each_kept(k, :one, [:succ, Conv, proc { |x| x * 2 }])
def rebound(x, n, t)
  first = x.send(n, 5, &t)
  t = :to_s
  [first, x.send(n, 6, &t)]
end
p rebound(k, :keep, :abs), rebound(k, :one, :succ), k.run
[:abs, Conv].each { p k.send(%i[keep one][0], 7, &_1) }
s = :to_s
p k.send(%i[keep one][0], 8, &s)
s = :abs
p k.run
