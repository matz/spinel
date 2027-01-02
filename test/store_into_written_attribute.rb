# An Array or a Hash that an attribute writer stores takes any value a method of the object, or its reader, puts there.
class Or
  attr_accessor :list, :opts
  def add(x) = (@list ||= []) << x
  def put(k, v) = (@opts ||= {})[k] = v
end
a, h = [1], { a: 1 }
o = Or.new
o.list = a
o.opts = h
o.add("s")
o.put("b", 2)
p o.list, a, o.opts, h
o = Or.new
o.add(2)
o.put(:z, 1)
p o.list, o.opts

class Started
  attr_accessor :list, :opts
  def initialize
    @list = []
    @opts = {}
  end
  def add(x) = @list << x
  def put(k, v) = @opts[k] = v
  def take(list, opts)
    self.list = list
    self.opts = opts
    self
  end
end
a, h = [1.5], { "a" => 1 }
s = Started.new.take(a, h)
s.add(:x)
s.put(3, nil)
p a, h, Started.new.list, Started.new.opts

class Sub < Started
  def fill = add("sub")
end
a = [1]
u = Sub.new
u.list = a
u.fill
p a, u.list.equal?(a)

# a store through the reader alone
class Bare
  attr_accessor :opts
end
h = { a: 1 }
b = Bare.new
b.opts = h
b.opts["s"] = 2
p b.opts, h
