# A header under a builtin, written before and after the program opens the
# builtin, names one class: the builtin's constant. A header after the
# builtin's own `class` body used to make a second class, and the methods
# of the first were lost.

class Integer::Unit
  def a = 1
end
class Integer
  def unit = Unit.new
end
class Integer::Unit
  def b = 2
end
module M
  class Unit
    def a = :m
  end
  def self.r = Unit.new.a
end
class Integer::Unit
  def c = 3
end

u = 5.unit
p u.a, u.b, u.c, u.class, M.r
p Integer::Unit.instance_methods(false).sort
p Integer.const_get(:Unit).new.a, M.const_get(:Unit).new.a

# the program's own module of a builtin's name comes first in its body
module App
  module String; end
  class String::Helper
    def w = :app
  end
  def self.w = String::Helper.new.w
end
class String::Helper
  def w = :core
end
p App.w, String::Helper.new.w, App::String::Helper.name, String::Helper.name
