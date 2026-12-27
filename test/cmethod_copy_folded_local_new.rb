# a class method that builds the receiving class into a local, sets it up and
# answers it: each class gets its own object, through its own overrides
class Model
  attr_accessor :name, :size, :note
  def self.tag = "model"
  def self.build(n)
    obj = new
    obj.name = n
    obj.size = tag.size
    obj
  end
  def self.touched(n)
    r = new
    r.name = "#{tag}:#{n}"
    r.touch
    r
  end
  def self.shown(n)
    o = new
    o.name = n
    "#{o.class} #{o.name} #{o.kind} #{o.instance_variables.inspect} #{tag}"
  end
  def self.listed(ns)
    ns.map do |n|
      o = new
      o.name = n + tag
      o
    end
  end
  def self.captured(n)
    o = new
    [1, 2, 3].each { |i| o.size = (o.size || 0) + i }
    o.name = "#{n}#{tag}"
    set = -> { o.note = "noted" }
    set.call
    o
  end
  def self.pair(n)
    a = new
    b = new
    a.name = n
    b.name = a.name + tag
    a.note = b.name
    [a, b]
  end
  def self.either(n)
    o = new
    return nil if n.empty?
    o.name = n
    o
  end
  def self.keep(n)
    o = new
    o.name = n
    store(o)
    o
  end
  def self.store(o)
    LOG << "#{tag} #{o.class} #{o.name}"
  end
  def touch = @size = 1
  def kind = "plain"
end
LOG = []
class Car < Model
  attr_accessor :wheels
  def self.tag = "carriage"
  def self.store(o)
    o.wheels = 4
    LOG << "car #{o.wheels} #{o.name}"
  end
end
class Bus < Model
  def self.tag = "bus"
  def initialize
    @seats = 40
    @note = "new bus"
  end
  attr_reader :seats
  def kind = "bus #{@seats}"
end
class Van < Model
  def self.tag = "van"
  def touch = @size = 77
end
class Mini < Car
  def initialize
    @wheels = 3
    @size = 9
  end
end

# a subclass whose writer is its own
class Named
  attr_accessor :name
  def self.tag = "named"
  def self.build(n)
    o = new
    o.name = n
    puts tag
    o
  end
end
class Loud < Named
  def self.tag = "loud"
  def name=(n)
    @name = n.upcase
  end
end
class Soft < Named
  def self.tag = "soft"
end

# a subclass that keeps another type in an ivar of its parent's
class Cell
  attr_accessor :v, :w
  def self.tag = "cell"
  def self.of(x)
    c = new
    c.v = x
    c.w = tag
    c
  end
end
class Wide < Cell
  def self.tag = "wide"
  attr_accessor :extra
  def grow
    @v = "text"
    @extra = [1, 2]
    self
  end
end

# exceptions, Array subclasses
class Oops < StandardError
  attr_accessor :code
  def self.tag = 1
  def self.with(c)
    e = new("oops #{c}")
    e.code = c + tag
    e
  end
end
class Worse < Oops
  def self.tag = 100
  attr_accessor :more
end
class Stack < Array
  attr_accessor :label
  def self.tag = "stack"
  def self.filled(n)
    s = new
    n.times { |i| s << i }
    s.label = tag
    s
  end
end
class Tall < Stack
  def self.tag = "tall"
end

def show(m) = p([m.class, m.name, m.size, m.note, m.kind])

[Model, Car, Bus, Van, Mini].each do |k|
  show k.build("a")
  show k.touched("b")
  puts k.shown("c")
  k.listed(%w[x y]).each { |m| show m }
  show k.captured("d")
  k.pair("e").each { |m| show m }
  p k.either("").nil?
  show k.either("f")
  show k.keep("g")
end
puts LOG
p Car.build("z").wheels, Bus.build("q").seats, Mini.build("m").wheels, Car.keep("h").wheels
p Cell.of(1).v, Wide.of(2).v, Wide.of(2).w, Wide.of(3).grow.v, Wide.of(3).grow.extra
[Named, Loud, Soft].each { |k| o = k.build("n"); p [o.class, o.name] }
[Oops, Worse].each { |k| e = k.with(3); p [e.class, e.message, e.code] }
begin
  raise Worse.with(5)
rescue Oops => e
  p [e.class, e.message, e.code]
end
[Stack, Tall].each { |k| s = k.filled(3); p [s.class, s.to_a, s.label] }
