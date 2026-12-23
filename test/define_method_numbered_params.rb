# A define_method block that takes `_1` or `it` takes the method's arguments.
class Named
  define_method(:one) { _1 }
  define_method(:its) { it }
  define_method(:two) { [_1, _2] }
  define_method(:second) { [_2] }
  define_method(:nested) { [it, [1].map { it * 10 }, [2].map { _1 }] }
  define_method(:inner) { [[1, 2]].map { it } }
end
x = Named.new
p x.one(1), x.its([2, 3]), x.two(3, 4), x.second(5, 6), x.nested(0), x.inner
p [Named.instance_method(:one).arity, x.method(:one).arity, Named.instance_method(:one).parameters]
p [Named.instance_method(:its).arity, x.method(:its).arity, Named.instance_method(:its).parameters]
p [Named.instance_method(:two).arity, x.method(:two).arity, Named.instance_method(:two).parameters]
p [Named.instance_method(:second).arity, x.method(:second).arity, Named.instance_method(:second).parameters]
p [Named.instance_method(:inner).arity, x.method(:inner).arity, Named.instance_method(:inner).parameters]
[[:one, []], [:one, [1, 2]], [:its, []], [:two, [1]], [:second, [1, 2, 3]], [:inner, [1]]].each do |m, args|
  x.public_send(m, *args)
rescue ArgumentError => e
  puts e.message
end

class Given
  send(:define_method, :sent) { it + 1 }
  define_method(:lambda, -> { it })
  define_method(:proc, &proc { _1 })
  STORED = proc { _1 + _2 }
  define_method(:stored, STORED)
end
p Given.new.sent(1), Given.new.lambda(2), Given.new.proc(3), Given.new.stored(4, 5)
p Given.instance_method(:lambda).parameters

class Looped
  [:p, :q].each { |n| define_method("x_#{n}") { [n, _1] } }
  [:r].each { |n| define_method(n) { "#{n} #{it}" } }
end
p Looped.new.x_p(1), Looped.new.x_q(2), Looped.new.r(3)
p Looped.instance_method(:x_q).arity, Looped.instance_method(:x_q).parameters

class Runtime
  def self.make(name) = define_method(name) { it.to_s }
  make(:made)
end
p Runtime.new.made(6)
p Class.new { define_method(:a) { _1 * 2 } }.new.a(7)

module Mixed
  define_method(:mixed) { it }
end
class Includer
  include Mixed
end
p Includer.new.mixed(:m)

Record = Struct.new(:v) do
  define_method(:add) { v + it }
end
p Record.new(1).add(2)
