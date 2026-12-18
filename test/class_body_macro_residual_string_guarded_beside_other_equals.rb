# As class_body_macro_residual_string_guarded, in a program that also
# defines == and != on classes and modules no String has among its
# ancestors (one mixed into a class of its own), and sends a computed name
# with one argument: neither may change what the guard's `!=` on the
# String or its `raise` runs, so the expansion still checks the String and
# the program runs as in CRuby.
module Digestish
  def ==(o) = o.is_a?(Digestish)
end
class Sum
  include Digestish
end
class Point
  attr_reader :x
  def initialize(x) = @x = x
  def ==(o) = o.is_a?(Point) && o.x == x
  def !=(o) = !(self == o)
end
class Handler
  def initialize(name) = @name = name
  def run(target, arg) = target.send(@name, arg)
end
class Registry
  def self.cols = (@cols ||= [])
  def self.add(c) = cols << (ARGV.size > 5 ? c << "!" : c)
end
module Macros
  def belongs_to(name)
    fk = "#{name}_id"
    Registry.add(fk)
    define_method(fk) { fk }
  end
end
class Comment
  extend Macros
  belongs_to :todo
end
p Comment.instance_methods(false), Registry.cols, Comment.new.todo_id
p Sum.new == Sum.new, Point.new(1) != Point.new(2)
p Handler.new(:+).run(1, 2)
