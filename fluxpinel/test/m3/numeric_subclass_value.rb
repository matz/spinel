# % and the calls over it, eql? and Hash keys, dup and clone of an object of a subclass of Numeric
class K < Numeric
  attr_reader :v
  def initialize(v) = @v = v
  def raw(o) = o.is_a?(K) ? o.v : o
  def ==(o) = o.is_a?(K) && v == o.v
  def hash = v.hash
  def -(o) = K.new(v - raw(o))
  def *(o) = K.new(v * raw(o))
  def /(o) = K.new(v / raw(o))
  def <(o) = v < raw(o)
  def >(o) = v > raw(o)
  def floor = v.floor
  def coerce(o) = [K.new(o), self]
  def inspect = "K(#{v})"
end
class L < K; undef_method :coerce; end
class R < K; def respond_to?(n, all = false) = n != :coerce && super; end
k = K.new(7)
p k % 4, k.modulo(4), k.divmod(4), k.remainder(4), 9 % k, k.send(:%, 4)
h = { K.new(1) => :a }
p h[K.new(1)], h[K.new(2)], h[1], [K.new(1), K.new(1), K.new(2)].uniq
p k.eql?(K.new(7)), k.eql?(L.new(7)), k.eql?(7), k.equal?(K.new(7))
[L, R].each do |c|
  p 1 - c.new(2)
rescue NameError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
p k.dup.equal?(k), k.clone.equal?(k), k.clone(freeze: true).equal?(k), k.method(:dup).owner
[{ freeze: false }, { freeze: 1 }, { frozen: 1 }].each do |o|
  k.clone(**o)
rescue ArgumentError => e
  puts e.message
end
