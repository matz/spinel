# Code of the program's appends to the class's state by the class's name, but
# the statements before the macro run none of it: some keep a reader's answer,
# and `||=` calls no method of what the instance variable holds.
class Filler
  def fill = Base.list << :b
end

module Macros
  def make
    define_method("title_#{@list.size}") { 1 }
  end
end

class Base
  extend Macros
  def self.list = @list
  def self.width(v = @width) = v
  @list = [:a]
  @width = 3
  WIDTH = width
  w = width
  @depth = w
  @height ||= 4
  make
end
p Base.instance_methods(false)
p Base::WIDTH
Filler.new.fill
p Base.list
