# A call of a name whose def stands further down the load, at the top of a
# file or a class body, runs another method of the name, or that def once
# the walk has passed it: the def's body says what it may do, as an earlier
# def's does. When it defines nothing, a class-body macro after such a call
# is expanded. Here `Object.new` may run any initialize, Later's among them.
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { name.to_s }
  end
end
class Todo
  extend Macros
  def self.declare(n) = (@names ||= []) << [n, Object.new]
  def self.names = @names.map(&:first)
  attribute :title
  attribute :body
end
class Later
  def initialize(x) = @x = x * 2
  def x = @x
end
t = Todo.new
p t.title
p t.body
p Todo.names
p Later.new(21).x
