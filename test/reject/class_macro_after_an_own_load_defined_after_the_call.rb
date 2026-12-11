# The class defines load after the method that calls it: that method may
# run before the def does, when load is still Kernel's; refused.
class Coder
  def load_file(path) = load(path)
  def load(s) = s.size
end
K = Coder
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { @h[name] }
  end
end
class Todo
  extend Macros
  def initialize = @h = {title: 1, body: 2}
  def self.declare(n) = (@names ||= []) << K.new.load_file(n.to_s)
  attribute :title
  attribute :body
end
p Todo.new.title
