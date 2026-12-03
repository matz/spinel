# An alias of a name Kernel#load (or Module#include, ...) has copies the
# method the old name finds where the alias runs. When that is the
# program's own (here Store#load, as JSON::Coder has `def load` and
# `alias parse load`), a call of the alias runs what the program's
# methods of the old name do, not a file load. When those neither define
# nor write anything the record cannot follow, a class-body macro after
# the call is expanded.
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { name.to_s }
  end
end
class Store
  def initialize = @names = []
  def load(n) = (@names << n.to_s; self)
  alias parse load
  def names = @names
end
class Todo
  extend Macros
  def self.store = (@store ||= Store.new)
  def self.declare(n) = store.parse(n)
  attribute :title
  attribute :body
end
t = Todo.new
p t.title
p t.body
p Todo.store.names
