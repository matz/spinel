# A public_send of a computed name on self reaches an attr_writer that only a
# subclass, or a module the subclass includes, has.
def t
  p yield
rescue NoMethodError => e
  p e.message[/\A[^']*'[^']*'/]
rescue ArgumentError => e
  p e.message
end

module Put
  def put(k, v) = public_send("#{k}=", v)
end

class Base
  include Put
  def initialize(h = {}) = h.each { |k, v| public_send("#{k}=", v) }
  def set(k, v) = public_send("#{k}=", v)
  def put_self(k, v) = self.public_send("#{k}=", v)
  def put_splat(k, *a) = public_send("#{k}=", *a)
  def maybe(k, v) = respond_to?("#{k}=") ? public_send("#{k}=", v) : :none
end

class Leaf < Base
  attr_accessor :el
  attr_writer :wo
  def seen = [@el, @wo]
end

class Deeper < Leaf
  attr_accessor :deep
end

module Mix
  attr_accessor :mod
end

class Mixed < Base
  include Mix
end

a = Leaf.new
t { a.set(:el, 1) }
p a.seen
t { a.set(:wo, 2) }
p a.seen
t { a.put(:el, 3) }
t { a.put_self(:el, 4) }
t { a.put_splat(:el, 5) }
t { a.put_splat(:el) }
t { a.put_splat(:el, 1, 2) }
t { a.maybe(:el, 6) }
t { a.maybe(:zz, 6) }
t { a.set(:zz, 1) }
t { Base.new.set(:el, 1) }
t { Base.new.maybe(:el, 1) }
t { Leaf.new(el: 7, wo: 8).seen }
d = Deeper.new
t { d.set(:deep, 9) }
t { d.set(:el, 10) }
p d.deep, d.el
m = Mixed.new
t { m.set(:mod, 11) }
p m.mod
