# Kernel's load, require and require_relative are private: a call with a
# receiver that is a class or module of the program's (here Store.load,
# as JSON.load) does not reach them, and runs the program's method of the
# name instead, not a file load. When that neither defines nor writes
# anything the record cannot follow, a class-body macro after the call is
# expanded.
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { name.to_s }
  end
end
module Store
  def self.load(n) = names << n.to_s
  def self.names = (@names ||= [])
end
class Todo
  extend Macros
  def self.declare(n) = Store.load(n)
  attribute :title
  attribute :body
end
t = Todo.new
p t.title
p t.body
p Store.names
