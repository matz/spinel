# Module#set_temporary_name gives an anonymous class or module a name that
# a constant replaces

c = Class.new(Object)
p c.name
p c.set_temporary_name("fake<x>").equal?(c)
p c.name, c.to_s, c.inspect, c.name.frozen?
p c.new.inspect.sub(/0x\h+/, "0x")
p c.set_temporary_name(nil).name
p c.to_s.sub(/0x\h+/, "0x")

[["", ArgumentError], ["Foo", ArgumentError], ["Foo::Bar", ArgumentError], [1, TypeError]].each do |n, _|
  begin
    c.set_temporary_name(n)
  rescue => e
    p e.class, e.message
  end
end
p c.set_temporary_name("foo::Bar").name, c.set_temporary_name("Foo::").name, c.set_temporary_name("a b").name

begin
  String.set_temporary_name("x")
rescue => e
  p e.class, e.message
end

m = Module.new
m.set_temporary_name("fake<m>")
p m.name, m.inspect

d = Class.new
d.set_temporary_name("fake<d>")
p Class.new(d).name
Outer = Module.new
Outer.const_set(:In, d)
p d.name

c.set_temporary_name("fake<y>")
K = c
p c.name
begin
  c.set_temporary_name("zz")
rescue => e
  p e.class, e.message
end

["::Foo", "Ä", "Éa", "é", "ω", "::", "ä::B", "A::ä"].each do |n|
  begin
    p Class.new.set_temporary_name(n).name
  rescue => e
    p e.class, e.message
  end
end
p Class.new.set_temporary_name("blk<c>") { raise "ran" }.name
s = Object.new
def s.to_str = "coerced<x>"
p Class.new.set_temporary_name(s).name
begin
  Class.new.set_temporary_name(:sym)
rescue => e
  p e.class, e.message
end

# a constant under a temporary name keeps a provisional name, and the
# names below follow the name of the module
m = Module.new
c = Class.new
m.const_set(:C, c)
p c.name.sub(/0x\h+/, "0x")
m.set_temporary_name("tmp<m>")
d = Module.new
c.const_set(:D, d)
p c.name, d.name
p d.set_temporary_name("own<d>").name
m.set_temporary_name("next<m>")
p c.name, d.name
m.set_temporary_name(nil)
p c.name, d.name, d.inspect.sub(/0x\h+/, "0x")
x = Class.new
x.set_temporary_name("x<x>")
m.const_set(:X, x)
p x.name.sub(/0x\h+/, "0x")
m.set_temporary_name("last<m>")
Fixed = m
p m.name, c.name, d.name, x.name
begin
  d.set_temporary_name("q")
rescue => e
  p e.class, e.message
end
t = Module.new.set_temporary_name("t<m>")
y = Class.new.set_temporary_name("y<y>")
t.const_set(:Y, y)
p y.name
t.set_temporary_name("u<m>")
p y.name

# renaming a module whose constants form a cycle
a = Module.new
b = Module.new
a.const_set(:A, b)
b.const_set(:Back, a)
a.set_temporary_name("tmp<a>")
p a.name, b.name

# a to_str that assigns the class to a constant
k = Class.new
o = Object.new
o.define_singleton_method(:to_str) { Perm = k; "late<k>" }
p k.set_temporary_name(o).name, Perm.name
p k.set_temporary_name("again<k>").name

# a chain of 70 nested modules follows the name of the root
root = Module.new
cur = root
70.times { |i| n = Module.new; cur.const_set(:"M#{i}", n); cur = n }
root.set_temporary_name("t<r>")
p cur.name.count(":") / 2, cur.name.start_with?("t<r>::M0::M1"), cur.name.end_with?("::M69")
Deep = root
p cur.name.start_with?("Deep::M0::M1"), cur.name.end_with?("::M69")

# a provisional constant leaves the names under the value as they are
m = Module.new.set_temporary_name("t<m>")
n = Module.new
inner = Module.new
n.const_set(:I, inner)
n.const_set(:Back, m)
m.const_set(:A, n)
p n.name, m.name, inner.name.sub(/0x\h+/, "X")

# the count of arguments
[[], ["a<b>", 1]].each do |args|
  Class.new.set_temporary_name(*args)
rescue ArgumentError => e
  p e.message
end

# a String keeps its own value, whatever its to_str says
s = Class.new(String) { def to_str = "Foo" }
p Class.new.set_temporary_name(s.new("ok<s>")).name
