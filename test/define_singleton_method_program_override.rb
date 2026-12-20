# A program's own define_singleton_method answers a call of that name in
# its place: it runs, and the method the builtin would define is not there:
# a reopened Module's, a class's own class method (a subclass's call too),
# a module's the class or a class up its chain extends, directly or
# through one that includes it; from a class method's body, one defined or
# extended after it too.
class Module
  def define_singleton_method(n, &b) = "module's #{n}"
end
module Box; end
p Box.define_singleton_method(:w) { 2 }
p Box.respond_to?(:w)

class Own
  def self.define_singleton_method(n, &b) = "own #{n}"
  define_singleton_method(:v) { 3 }
end
p Own.respond_to?(:v)

module Hooked
  def define_singleton_method(n, &b) = "hooked #{n}"
end
class Ext
  extend Hooked
  define_singleton_method(:t) { 5 }
end
p Ext.respond_to?(:t)

class Base
  def self.define_singleton_method(n, &b) = "base #{n}"
end
class Sub < Base
  define_singleton_method(:s) { 6 }
end
p Sub.respond_to?(:s)

class Root; end
Root.extend(Hooked)
class Leaf < Root
  define_singleton_method(:l) { 7 }
end
p Leaf.respond_to?(:l)

class Deferred
  def self.install(n)
    define_singleton_method(:d) { n }
  end
  def self.define_singleton_method(n, &b) = "deferred #{n}"
end
class Mixed
  def self.install(n)
    define_singleton_method(:x) { n }
  end
end
Mixed.extend(Hooked)
p Deferred.install(8), Deferred.respond_to?(:d), Mixed.install(9).class, Mixed.respond_to?(:x)

module Inner
  def define_singleton_method(n, &b) = "inner #{n}"
end
module Outer
  include Inner
end
class Wrapped
  extend Outer
  define_singleton_method(:v) { 10 }
end
class WrappedLater
  def self.install(n)
    define_singleton_method(:v) { n }
  end
end
WrappedLater.extend(Outer)
p Wrapped.respond_to?(:v), WrappedLater.install(11), WrappedLater.respond_to?(:v)
