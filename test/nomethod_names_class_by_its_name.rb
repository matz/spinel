# A NoMethodError's text named a Class.new class by its display form,
# #<Class:0x...>, where the class answers its own name: CRuby asks the class
# ("undefined method 'foo' for an instance of MyClass"), and the name a
# superclass's singleton answers counts for a subclass. The class's to_s and
# inspect stay as they were; a name that is nil, no String, or raises prints
# the display form.
def t; yield; rescue Exception => e; "#{e.class}: #{e.message.sub(/0x\h+/, '0x..')}"; end
klass = Class.new { def self.name; "MyClass"; end }
p t { klass.new.foo }, t { klass.foo }, klass.name, klass.to_s.sub(/0x\h+/, '0x..')
class Named; def self.name; "Renamed"; end; end
p t { Named.new.foo }, t { Named.foo }, Named.to_s, Named.inspect, Named.name
sub = Class.new(Named)
p t { sub.new.foo }, t { sub.foo }
held = [klass.new, 1].first
p t { held.foo }
nilname = Class.new { def self.name; nil; end }
p t { nilname.new.foo }, t { nilname.foo }
intname = Class.new { def self.name; 42; end }
p t { intname.new.foo }
raiser = Class.new { def self.name; raise "boom"; end }
p t { raiser.new.foo }
plain = Class.new
p t { plain.new.foo }, t { plain.foo }
mod = Module.new { def self.name; "MyMod"; end }
p t { mod.foo }
quiet = Class.new { def self.name; "Quiet"; end }
p t { quiet.new.foo }, t { quiet.foo }
# The name method may rescue an error of its own: the outer error keeps its
# receiver and arguments. One that fails the same way is asked once. A name
# with optional parameters counts, and a changed answer is read again.
def err; yield; rescue NoMethodError => e; e; end
class Rescuer; def self.name = (raise "no" rescue "Inner"); end
e = err { Rescuer.new.foo(1, 2) }
p e.message, e.receiver.class.equal?(Rescuer), e.args
e = err { Rescuer.bar(3) }
p e.message, e.receiver.equal?(Rescuer), e.args
$asked = 0
class Failing; def self.name; $asked += 1; bogus; end; end
p err { Failing.new.foo }.message, $asked
class Optional; def self.name(unused = nil) = "Opt"; end
class Rest; def self.name(*r) = "Rest"; end
p err { Optional.new.foo }.message, err { Optional.foo }.message, err { Rest.new.foo }.message
$label = +"First"
changing = Class.new { def self.name = $label }
2.times { p err { changing.new.zork }.message, err { changing.zork }.message; $label.replace("Other") }
class Parent; def self.name = "Pa"; private def pv = "x"; end
class Child < Parent; def self.name = "Ch"; end
p t { Parent.new.pv }, t { Child.new.pv }, t { [Child.new, Parent.new].first.zork }
# The arguments run before the class is asked; a name that yields its fiber
# leaves another fiber's errors free to ask their own classes.
class Counted; def self.name = "N#{$arg}"; end
$arg = 0
p err { Counted.new.missing($arg = 1) }.message, err { [Counted, 1].first.new.missing($arg = 2) }.message
class Yielding; def self.name; Fiber.yield 1; "Yn"; end; end
class Other; def self.name = "On"; end
fiber = Fiber.new { err { Yielding.new.zz }.message }
p fiber.resume, err { Other.new.zz }.message, fiber.resume
# Two fibers suspended in name at once; each then fails inside its own name.
$calls = 0
class Twice; def self.name; $calls += 1; Fiber.yield 1; bogus_in_name; end; end
fa = Fiber.new { err { Twice.new.zz }.message }
fb = Fiber.new { err { Twice.new.yy }.message }
p fa.resume, fb.resume, fa.resume, fb.resume, $calls
# ...and 40 at once.
many = Array.new(40) { Fiber.new { err { Twice.new.zz }.message } }
many.each(&:resume)
p many.map(&:resume).uniq, $calls
# A subclass of a builtin answers its own name too, held boxed or typed.
class Bag < Array; def self.name = "BagName"; end
p err { [Bag.new, 1].first.zork }.message, err { Bag.new.zork }.message
