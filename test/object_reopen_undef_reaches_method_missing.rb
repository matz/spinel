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

# A module Object prepends stands ahead of Object's table: its method
# answers past an undef of the name there, a top-level one or one in a
# reopening of Object.
module Pre
  def pr1 = :prepend
  def pr2 = :prepend
end
class Object
  prepend Pre
end
def pr1 = :top
undef pr1
def pr2 = :top
class Object
  undef pr2
end
class Qux
  def method_missing(name, *) = [:qux, name]
  def call1 = pr1
  def call2 = pr2
end
p Qux.new.call1
p Qux.new.call2
