# An alias copies the method its old name finds where the alias runs. When
# that is the program's own (here Cols#update, though Hash and Set have an
# update too), a call of the alias runs what the program's methods of the
# old name do. When those neither define nor write anything the record
# cannot follow, a class-body macro after the call is expanded.
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { name.to_s }
  end
end
class Cols
  def initialize = @names = []
  def update(n) = (@names << n; self)
  alias << update
  def names = @names
end
class Todo
  extend Macros
  def self.cols = (@cols ||= Cols.new)
  def self.declare(n) = cols << n
  attribute :title
  attribute :body
end
t = Todo.new
p t.title
p t.body
p Todo.cols.names
