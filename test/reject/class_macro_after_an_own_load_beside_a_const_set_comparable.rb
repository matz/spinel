# The class defines load, but a subclass mixes in a `Comparable` a const_set
# made Kernel in its scope, whose load stands ahead of the class's; refused.
module Shop; end
Shop.const_set(:Comparable, Kernel)
class Coder
  def load(s) = s.size
  def load_file(path) = load(path)
end
module Shop
  class Sub < Coder; prepend Comparable; end
end
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { @h[name] }
  end
end
class Todo
  extend Macros
  def initialize = @h = {title: 1, body: 2}
  def self.declare(n) = (@names ||= []) << Shop::Sub.new.load_file(n.to_s)
  attribute :title
  attribute :body
end
p Todo.new.title
