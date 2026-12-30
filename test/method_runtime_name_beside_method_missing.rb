# method(name) of a name only the run knows, in a program where a class answers names through method_missing.
class Bag
  def initialize = @h = { a: 1 }
  def respond_to_missing?(m, p = false) = @h.key?(m) || super
  def method_missing(m, *a) = @h.key?(m) ? @h[m] : super
end
class SajAll
  def initialize = @calls = []
  def hash_start(key) = @calls << [:hash_start, key]
  def add(a, b) = 1
end
class Other
  def hash_start = 2
end
def ar(o, n) = o.method(n).arity
p ar(SajAll.new, "hash_#{"start"}".to_sym), ar(Other.new, :hash_start), ar(SajAll.new, :add), ar(5, :+)
begin; ar(Bag.new, :hash_start); rescue NameError => e; puts e.message; end
m = Bag.new.method(:a)
p m.arity, m.call
def cl(o, n, *a) = o.method(n).call(*a)
p cl(SajAll.new, "ad#{"d"}".to_sym, 1, 2), cl(Other.new, :hash_start), cl("abc", :upcase)
module Later
  class Holder
    def initialize = @h = { b: 1 }
    def respond_to_missing?(m, p = false) = @h.key?(m) || super
    def method_missing(m, *a) = @h.key?(m) ? @h[m] : super
  end
end
p ar(Other.new, "hash_#{"start"}".to_sym), Later::Holder.new.method(:b).call
