# A const_set of the receiver's name in the class the call is made from
# (lowered to `Todo::Store = Kernel` before the walk) makes Store.load
# there Kernel.load, a file load. A class-body macro after it waits for
# it, refused.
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
class Todo; end
Todo.const_set(:Store, Kernel)
class Todo
  extend Macros
  def self.declare(n) = Store.load(n)
  attribute :title
  attribute :body
end
p Todo.new.title
