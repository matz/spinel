# A class taken out of a `*rest` or a `**rest` is the class itself: the rest
# is the Array or the Hash around the arguments, so `o[:r]` reads an element
# of it and is no `K[...]`, and `o.values` is no class method of K.
K = Struct.new(:q) do
  def self.zap(*a) = "K#{a.inspect}"
end

class Plain
  def self.pick(*a) = "Plain#{a.inspect}"
  def self.values(*a) = 5
end

class Reader
  def by_key(**o) = call(o[:r])
  def by_index(*o) = call(o[0])
  def call(r) = r.is_a?(Integer) ? r.to_s : r.zap(1)

  def by_values(**o) = call_plain(o.values.first)
  def call_plain(r) = r.is_a?(Integer) ? r.to_s : r.pick(2)
end

# a bare super hands a plain parameter into a rest, and a rest on to one
class Wraps < Reader
  def by_index(r) = super
end

class Takes
  def one(r) = r.is_a?(Integer) ? r.to_s : r.zap(3)
end

class Spreads < Takes
  def one(*o) = super
end

# kept by initialize
class Keeps
  def initialize(*o, **k)
    @o = o
    @k = k
  end

  def run = show(@o[0]) + show(@k[:r])
  def show(r) = r.is_a?(Integer) ? r.to_s : r.zap(4)
end

r = Reader.new
puts r.by_key(r: K), r.by_key(r: 3)
puts r.by_index(K), r.by_index(3)
puts r.by_key(**{ r: K }), r.by_index(*[K])
puts r.by_values(r: Plain), r.by_values(r: 3)
puts Plain.values(1)
puts Wraps.new.by_index(K), Wraps.new.by_index(3)
puts Spreads.new.one(K), Spreads.new.one(3)
puts Keeps.new(K, r: 3).run, Keeps.new(3, r: K).run
