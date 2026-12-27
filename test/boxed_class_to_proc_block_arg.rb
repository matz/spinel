# A class held in a boxed variable converts through its own to_proc as a block argument, private or not, beside a
# Symbol, a Proc, nil and an object; and a class without one is a TypeError wherever another class has one.
class K
  def self.to_proc = ->(x) { x * 2 }
end
class L
  class << self
    private def to_proc = ->(x) { x * 3 }
  end
end
class N; end
class O; def to_proc = ->(x) { x + 100 }; end
class Z; def self.to_proc = 5; end
module Y; def self.to_proc = nil; end
[K, L].each { |k| p [5].map(&k) }
[K, L, N, O.new, Z, Y, :succ, nil, String, 3, ->(x) { x - 1 }].each do |k|
  r = [5, 6].map(&k)
  p r.is_a?(Array) ? r : r.class
rescue TypeError => e
  p e.message
end
def y(v) = yield(v)
[K, O.new].each { |k| p y(2, &k) }
h = { a: K, b: L }
h.each { |n, k| p n, [1, 2].map(&k) }
h.each_value { |k| p [1].sum(&k), [3, 4].select(&k) }
module Q; end
def once = yield
[-> { [3].each(&N) }, -> { [3].map(&N) }, -> { once(&Q) }, -> { { a: 1 }.each(&N) }, -> { 3.times(&Q) }, -> { [1].each(&String) }].each do |f|
  p f.call
rescue TypeError => e
  p e.message
end
p [4].each(&K)
V = [K, L].last
p [1].map(&V)
