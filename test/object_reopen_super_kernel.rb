# A reopened Object method that calls super reaches Kernel's builtin, for
# a program object, a boxed builtin value and nil.

class Object
  def hash = super
  def dup = super
  def freeze = super
  def eql?(o) = super
  def ==(o) = super(o)
  def to_s = super()
  def inspect(...) = super
  def respond_to?(m, a = false) = super(m, a)
end

class K
  def initialize = @a = [1]
  attr_reader :a
end

k = K.new
[k, 1, "s", nil, :a, 2.5, [1], { a: 1 }].each do |x|
  d = x.dup
  puts [
    x.hash.is_a?(Integer), x.hash == x.hash, x.eql?(x), x == x, x.to_s.class, x.inspect.class,
    x.respond_to?(:to_s), x.respond_to?(:no_such_thing), d.class, d.equal?(x),
  ].inspect
end

p({ k => 1 }.size, { k => 1 }[k], 1.hash == 1.hash, k.hash == K.new.hash)
p k.eql?(K.new), k == K.new, k.eql?(k)

c = k.dup
p c.a.equal?(k.a), c.equal?(k)

f = K.new.freeze
p f.frozen?, f.equal?(f.freeze)
s = "lit".dup.freeze
p s.frozen?
p 1.freeze, nil.freeze, :a.freeze

class K
  def hash = super + 0
  def eql?(o) = super
end
p k.hash == k.hash, k.eql?(k), k.eql?(K.new)
p({ k => 5 }[k])
p [1].hash == [1].hash, "s".hash == "s".dup.hash, { a: 1 }.hash == { a: 1 }.hash, (1..2).hash == (1..2).hash

class Cp
  attr_reader :a
  def initialize(a) = @a = a
  def initialize_copy(o)
    puts "copy"
    @a = o.a + 10
  end
end
class CpSub < Cp; end
class Dp
  attr_reader :a
  def initialize(a) = @a = a
  def initialize_dup(o)
    super
    puts "dup"
    @a = o.a + 20
  end
end
p Cp.new(1).dup.a, CpSub.new(2).dup.a, Dp.new(3).dup.a
fc = Cp.new(4).freeze
dc = fc.dup
p dc.frozen?, dc.a, fc.frozen?
