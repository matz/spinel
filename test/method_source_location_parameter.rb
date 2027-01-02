# Method#source_location of a Method that a parameter holds: the position of
# the def the Method was made from.
module Mod
  def self.single = 1
  def included = 2
end

class Base
  attr_reader :name
  def greet = 1
  define_method(:made) { 3 }
end

class Sub < Base
  include Mod
  def greet = super
end

def line(m) = m.source_location.last

p Base.new.method(:greet).then { |m| m.source_location.last }
p Sub.new.method(:greet).then { |m| m.source_location[0] == __FILE__ }
p Sub.new.method(:greet).super_method.then { |m| m.source_location.last }
p [Base.new.method(:greet), Sub.new.method(:greet), Base.new.method(:made)].map { |m| line(m) }
p line(Sub.new.method(:included)), line(Mod.method(:single)), line(Base.new.method(:name))
p line(Sub.instance_method(:greet)), line(Sub.new.method(:greet).unbind)
p line(Base.instance_method(:greet).bind(Sub.new))
Sub.new.method(:greet).tap { |m| held = m; p held.source_location.last }
p method(:line).then { |m| line(m) }
