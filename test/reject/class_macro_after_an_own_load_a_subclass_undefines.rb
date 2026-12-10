# The class defines load and a method of it calls load on self, but a
# subclass undefines it: the call may reach Kernel#load, which may load a
# file that defines anything; refused.
class Coder
  def load(s) = s.size
  def load_file(path) = load(path)
end
class Sub < Coder; undef_method :load; end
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
