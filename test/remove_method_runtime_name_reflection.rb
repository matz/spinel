# After a remove_method by a name the run gives, method_defined?,
# instance_methods and respond_to? answer as the class's methods now are: a
# name the superclass still has stays defined, its own is gone. Removing a
# name the class has no method of (one it never had, one already removed,
# one an undef took away) raises NameError, and a super-only method with
# nothing behind it raises NoMethodError once removed.
class P
  def foo(x) = x + 1
  def bar = :pbar
end
class C < P
  def self.rm(*n) = n.each { |x| remove_method(x) }
  def self.ud(n) = undef_method(n)
  def foo(x) = x * 10
  def bar = :cbar
  def baz = :cbaz
  def qux = super
end
class D < C
  def foo(x) = super(x) + 100
end
def attempt
  p yield
rescue NameError => e
  puts "#{e.class}: #{e.message}"
end
c = C.new
d = D.new
names = %w[foo bar baz qux]
attempt { [c.foo(1), d.foo(1), c.bar, c.baz, P.new.foo(2), P.new.bar] }
attempt { C.rm(names[0]); :ok }
attempt { [c.foo(1), d.foo(1)] }
attempt { [C.method_defined?(:foo), C.method_defined?(:foo, false), C.instance_methods(false).sort] }
attempt { C.rm(names[0]) }
attempt { C.rm(names[2]) }
attempt { c.baz }
attempt { [c.respond_to?(:baz), C.method_defined?(:baz)] }
attempt { C.ud(names[1]); :ok }
attempt { C.rm(names[1]) }
attempt { c.bar }
attempt { C.rm(names[3]) }
attempt { c.qux }
attempt { D.rm("bar") }
