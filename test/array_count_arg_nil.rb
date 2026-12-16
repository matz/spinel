# nil as the count of flatten / max / min / permutation / cycle
a = [[1, [2]], [3]]
b = [3, 1, 2]
p a.flatten(nil)
p b.max(nil), b.min(nil)
p b.permutation(nil).to_a.size, b.permutation(nil).first
p b.first(2).flatten(nil)
p b.first(2).cycle(nil).lazy.first(3)
n = nil
p a.flatten(n)
p b.max(n), b.min(n)
p b.permutation(n).to_a.length
h = { a: 1, b: 0 }
p h.max(nil), h.min(nil), h.max(n), h.min(n)

def flat(a, n) = a.flatten(n)
p flat([[1, [2]]], nil), flat([[1, [2, [3]]]], 1), flat([[1, [2, [3]]]], 0)
def ext(a, n) = [a.max(n), a.min(n), a.permutation(n).to_a.size]
p ext([1, 2, 3], nil), ext([1, 2, 3], 2), ext([1, 2, 3], 0)
def hext(h, n) = [h.max(n), h.min(n)]
p hext({ a: 1, b: 0 }, nil), hext({ a: 1, b: 0 }, 1)

# the count read once, after the receiver
$log = []
def nested = ($log << :recv; [[1], [2, [3]]])
def ints = ($log << :recv; [4, 9, 2])
def count_of(n) = ($log << :count; n)
p nested.flatten(count_of(nil)), $log
$log.clear
p ints.max(count_of(nil)), ints.min(count_of(2)), $log
opts = { depth: nil, top: 2 }
p a.flatten(opts[:depth]), b.max(opts[:top]), b.max(opts[:depth]), b.min(opts[:none])
class Cfg
  attr_accessor :n
end
cfg = Cfg.new
p b.max(cfg.n), b.permutation(cfg.n).first
cfg.n = 2
p b.max(cfg.n), b.permutation(cfg.n).first
strs = %w[pear fig apple]
p strs.max(nil), strs.min(n), strs.max(cfg.n)
f = [1.5, 0.5]
p f.max(nil), f.min(opts[:depth])
mixed = [1, [2, [:a, ["s"]]]]
p mixed.flatten(nil), mixed.flatten(opts[:depth]), mixed.flatten(opts[:top])

# what CRuby refuses stays refused
begin
  (1..3).max(nil)
rescue TypeError => e
  p e.class
end
begin
  b.first(nil)
rescue TypeError => e
  p e.class
end
begin
  b.combination(nil)
rescue TypeError => e
  p e.class
end
begin
  b.max("2")
rescue TypeError => e
  p e.class
end
