# Marshal writes and reads the instance variables that a program gives an
# object under a name only the run knows, in the order they were set, with
# those its class declares
class Plain
  attr_accessor :a, :b
end
class Bare; end
class Kid < Plain
  attr_accessor :c
end
Rec = Struct.new(:m) do
  attr_accessor :extra
end
class List < Array
  attr_accessor :title
end
class Hooked
  attr_accessor :v
  def marshal_dump = [@v]
  def marshal_load(a)
    @v = a[0]
  end
end

names = %w[@x @y @z]
pl = Plain.new
pl.instance_variable_set(names[0], 1)
pl.a = "a"
pl.instance_variable_set(names[1], [pl.a, :s])
pl.b = 2.5
pl.instance_variable_set(names[2], nil)
bare = Bare.new
bare.instance_variable_set(names[1], { k: pl })
kid = Kid.new
kid.c = kid
kid.instance_variable_set(names[2], kid)
kid.a = 1
rec = Rec.new(5)
rec.extra = "e"
rec.instance_variable_set(names[0], 10**20)
only = Rec.new(6)
only.instance_variable_set(names[0], :sym)
hooked = Hooked.new
hooked.v = 9
hooked.instance_variable_set(names[0], 1)
untouched = Plain.new
untouched.b = 1

[pl, bare, rec, only, untouched, hooked].each do |o|
  s = Marshal.dump(o)
  p s
  l = Marshal.load(s)
  p l.class, l.instance_variables, l.instance_variables.map { |n| l.instance_variable_get(n).class }
  p Marshal.dump(l) == s
end
l = Marshal.load(Marshal.dump(pl))
p l.a, l.b, l.instance_variable_get(names[1]), l.instance_variable_defined?(names[2])
k = Marshal.load(Marshal.dump(kid))
p k.c.equal?(k), k.instance_variable_get(names[2]).equal?(k), k.a, k.instance_variables
r = Marshal.load(Marshal.dump(rec))
p r.m, r.extra, r.instance_variable_get(names[0])

list = List.new([1, 2])
list.title = "t"
list.instance_variable_set(names[0], 3)
m = Marshal.load(Marshal.dump(list))
p m.to_a, m.title, m.instance_variable_get(names[0]), m.class

# a subclass of a builtin keeps the order too
list = List.new
list << 1
list.instance_variable_set(["@x"].first, 2)
list.title = 3
d = Marshal.dump(list)
p d.index("@x") < d.index("@title")
