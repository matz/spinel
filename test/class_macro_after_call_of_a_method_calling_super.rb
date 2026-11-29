# A super calls the next method of its def's name, as a call of the name
# does: what the program's methods of that name may do, a builtin's among
# them. When none of them defines, a class-body macro after a call that may
# run such a def is expanded. Here `Object.new` may run AppError#initialize
# (an explicit super to StandardError's), and `Box#weight` runs a bare super
# in a block, to Base's weight.
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { name.to_s }
  end
end
class AppError < StandardError
  attr_reader :code
  def initialize(message = "failed", code = 0)
    super(message)
    @code = code
  end
end
class Base
  def weight = 2
end
class Box < Base
  def weight = [1].sum { super }
end
class Todo
  extend Macros
  def self.declare(n) = (@names ||= []) << [n, Object.new, Box.new.weight]
  def self.names = @names
  attribute :title
  attribute :body
end
t = Todo.new
p t.title
p t.body
p Todo.names.map { |n, _, w| [n, w] }
e = AppError.new("x", 3)
p [e.message, e.code]
