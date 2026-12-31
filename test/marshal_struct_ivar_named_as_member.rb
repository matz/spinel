# An instance variable that has the name of a Struct's member is beside the
# member: Marshal writes and reads each as itself
Pair = Struct.new(:m, :n)
s = Pair.new(1, 2)
names = ["@m", "@x"]
names.each { |n| s.instance_variable_set(n, "beside #{n}") }
l = Marshal.load(Marshal.dump(s))
p l, l.m, l.n, l.instance_variables, l.instance_variable_get("@m"), l.instance_variable_get(names[1])

class Pt
  attr_accessor :x, :name
  def initialize(x) = (@x = x; @name = "pt")
end
Held = Struct.new(:pt, :n) do
  attr_accessor :extra
end
h = Held.new(Pt.new(7), 1)
h.extra = "e"
{ "@pt" => [1, 2, 3], "@other" => 1 }.each { |k, v| h.instance_variable_set(k, v) }
l = Marshal.load(Marshal.dump(h))
p l.pt.x, l.pt.name, l.n, l.extra, l.instance_variables
p names.map { |n| l.instance_variable_get(n) }, l.instance_variable_get("@pt".dup)

one = Pair.new(3, nil)
one.instance_variable_set("@n", 4)
l = Marshal.load(Marshal.dump(one))
p l.m, l.n, l.instance_variables, l.instance_variable_get("@n")

Entry = Struct.new(:m)
class List
  attr_accessor :items
end
l = List.new
l.items = [1, 2]
e = Entry.new(7)
name = ["@m"].first
e.instance_variable_set(name, l.items)
a, b = Marshal.load(Marshal.dump([l, e]))
p b.m, b.instance_variable_get(name), b.instance_variable_get(name).equal?(a.items)

# freeze: true restores the shared container on the frozen Struct
l = List.new
l.items = [1, 2]
e = Entry.new(7)
e.instance_variable_set(name, l.items)
a, b = Marshal.load(Marshal.dump([l, e]), freeze: true)
p b.frozen?, b.instance_variable_get(name).equal?(a.items)
