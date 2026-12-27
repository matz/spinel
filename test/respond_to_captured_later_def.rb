# respond_to? of a name only the run knows, asked through a Method object or in
# a method, answers false for a def that has not run yet.
class Foo; end

def ask(o, n) = o.respond_to?(n)
def ask_all(o, n) = o.respond_to?(n, true)

o = Foo.new
m = o.method(:respond_to?)
s = "a"
sm = s.method(:respond_to?)

p m.call(:zork), m.call(:quux), m.call(:puts), m.call(:size), m.call(:to_s)
p sm.call(:quux), sm.call(:puts), sm.call(:size)
p ask(o, :puts), ask(5, :puts), ask($stdout, :puts), ask(s, :quux)
p ask_all(o, :puts), ask_all(o, :quux)
p ask("s", :size), ask(5, :size), ask([1], :size), ask(nil, :size), ask(o, :size)

class Foo
  def zork = 1
end
p m.call(:zork), sm.call(:zork), m.call(:quux)

class Object
  def quux = 1
  def puts(*) = 1
  def size = 1
end

p m.call(:zork), m.call(:quux), m.call(:puts), m.call(:size), m.call(:to_s)
p sm.call(:quux), sm.call(:puts), sm.call(:size)
p ask(o, :puts), ask(5, :puts), ask($stdout, :puts), ask(s, :quux)
p ask_all(o, :puts), ask_all(o, :quux)
p ask("s", :size), ask(5, :size), ask([1], :size), ask(nil, :size), ask(o, :size)
p m.call(:nope), ask(o, :nope)
