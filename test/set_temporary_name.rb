# Module#set_temporary_name on an anonymous class or module.
def t(n)
  puts "#{n} #{yield.inspect}"
rescue => e
  puts "#{n} #{e.class}: #{e.message}"
end

m = Module.new
t(:anon) { m.name }
t(:set) { [m.set_temporary_name("fake<m>").equal?(m), m.name, m.to_s, m.inspect] }
t(:again) { m.set_temporary_name("fake<m2>").name }
t(:nil) { [m.set_temporary_name(nil).name, m.to_s.start_with?("#<Module:0x")] }
t(:empty) { m.set_temporary_name("") }
t(:path) { m.set_temporary_name("A::B") }
t(:rooted) { m.set_temporary_name("::A") }
t(:lower) { m.set_temporary_name("a::B").name }
t(:integer) { m.set_temporary_name(1) }

k = Class.new
t(:class) { [k.set_temporary_name("#<k>").name, k.new.class.name, k.new.class] }
Named = k
t(:assigned) { [k.name, k.to_s] }
t(:permanent) { k.set_temporary_name("x<y>") }

mods = 2.times.map { |i| Module.new.set_temporary_name("m<#{i}>") }
t(:each) { mods.map(&:name) }
Second = mods[1]
t(:one_assigned) { mods.map(&:name) }

class Foo; end
module Bar; end
t(:named_class) { Foo.set_temporary_name("x<y>") }
t(:named_module) { Bar.set_temporary_name(nil) }
t(:core) { String.set_temporary_name("x<y>") }
# the argument is evaluated before a named class raises, and converted after
def arg = (puts "arg"; "x<>")
t(:evaluated) { String.set_temporary_name(arg) }
t(:unconverted) { String.set_temporary_name(1) }
t(:capital) { Module.new.set_temporary_name("\u00C9t") }
t(:small) { Module.new.set_temporary_name("\u00E9t").name }

# a constant path through a value names a class that has a temporary name
module Ns; end
w = Class.new
w.set_temporary_name("tmp<w>")
ns = [Ns, 1][0]
ns::K = w
t(:cpath) { [w, w.name] }
t(:cpath_again) { w.set_temporary_name("x<y>") }
# the argument's to_str answers a fresh String, held over the capital check
class Wide
  def to_str = "\u00E9" + "t<" + "w" * 40 + ">"
end
t(:fresh) { 3.times.map { Module.new.set_temporary_name(Wide.new).name.size }.uniq }
