# The class defines load, but a subclass makes load an alias of require:
# the call on self runs Kernel#require; refused.
class Coder
  def load(s) = s.size
  def load_file(path) = load(path)
end
class Sub < Coder; alias_method :load, :require; end
K = Sub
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
