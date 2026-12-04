# The same through a Method of const_set, which sets the constant where
# the record does not see the name written: Store.load is then
# Kernel.load, a file load. A class-body macro after it waits for it,
# refused.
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
Todo.method(:const_set).call(:Store, Kernel)
class Todo
  extend Macros
  def self.declare(n) = Store.load(n)
  attribute :title
  attribute :body
end
p Todo.new.title
