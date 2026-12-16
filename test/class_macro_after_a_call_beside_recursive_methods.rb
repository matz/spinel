# A class-body macro after a call of a method of the class, in a program
# with a method that writes and calls itself (Registry.add) and one the
# runtime calls back that calls itself (Tree#to_s). What to_s may do is
# asked while add is, whose own guess is "writes" by then. to_s does not
# call add, so that guess is none of its own: it writes nothing, label(3)
# leaves @on as it is, and the macro is expanded.
module Macros
  def attribute(name)
    define_method(name) { "#{name}!" } if @on
  end
  def on! = @on = true
end
class Tree
  def initialize(kids) = @kids = kids
  def to_s = "(" + @kids.map { |k| k.to_s }.join(" ") + ")"
end
class Registry
  def self.add(list, n)
    list << "item #{n}"
    add(list, n - 1) if n > 0
    @size = list.size
  end
  add([], 2)
end
class Post
  extend Macros
  def self.label(n) = "<#{n}>"
  on!
  label(3)
  attribute :title
end
puts Tree.new([Tree.new([])]).to_s
p Post.instance_methods(false)
