# An undef in a reopening of Object takes the method away from every class
# whose chain reaches Object, top-level defs included: a call in a method
# body reaches method_missing, as CRuby.
def hi = :defined
class Object
  undef hi
end
class Foo
  def method_missing(name, *) = [:foo, name]
  def call = hi
  def call2 = self.hi
end
p Foo.new.call
p Foo.new.call2

# A def in the reopening, taken away by a later one.
class Object
  def yo = :defined
end
class Object
  undef yo
end
class Bar
  def method_missing(name, *) = [:bar, name]
  def call = yo
end
p Bar.new.call

# A top-level def after the undef defines the name again.
def bye = :first
class Object
  undef bye
end
class Baz
  def method_missing(name, *) = [:baz, name]
  def call = bye
end
def bye = :again
p Baz.new.call
