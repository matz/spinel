# A class-body macro whose define_method takes its name from a parameter
# compiles where its hook calls a method that calls `load` or `require`,
# without a receiver or on self, in a class that defines that name
# itself: the call runs the class's own method, not Kernel's, so it loads
# no file.
class Coder
  def load(source) = source.size
  def load_file(path) = self.load(path)
end

class Reader
  def load(source) = source.reverse
  def read(path) = load(path)
end

class Loader
  def require(name) = name.upcase
  def load_all(names) = names.map { |n| fetch(n.to_s) }
  def fetch(n) = self.require(n)
end

module Macros
  def attribute(name)
    declare(name)
    define_method(name) { @h[name] }
  end
end

class Todo
  extend Macros
  def initialize = @h = {title: "t", body: "b"}
  def self.declare(n)
    s = n.to_s
    (@names ||= []) << [Coder.new.load_file(s), Reader.new.read(s), Loader.new.load_all([n])]
  end
  def self.names = @names
  attribute :title
  attribute :body
end

todo = Todo.new
puts todo.title, todo.body
p Todo.names
