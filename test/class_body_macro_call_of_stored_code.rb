# A class-body macro whose define_method takes its name from a parameter
# compiles where the program also calls code it holds as a value (a
# lambda's `call`, `.()`): the load record asks what the blocks and
# lambdas the program writes may do, not anything.
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { @h[name] }
  end
end

class Loader
  def initialize(cb) = @cb = cb
  def call(v) = on_load(v)
  def on_load(v) = (cb = @cb; cb ? cb.call(v) : v)
end

class Each
  def initialize(b) = @b = b
  def each = yield(@b.(3))
end

class Todo
  extend Macros
  def initialize = @h = {title: "t", body: "b"}
  def self.declare(n) = (@names ||= []) << n.to_s
  def self.names = @names
  attribute :title
  attribute :body
end

todo = Todo.new
puts todo.title, todo.body
p Todo.names
p Loader.new(->(v) { v * 2 }).call(3)
p Loader.new(nil).call(3)
Each.new(proc { |v| v + 1 }).each { |x| p x }
