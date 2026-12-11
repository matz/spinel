# A class-body macro whose hook calls a program's method named `require` with a Symbol (`params.require(:todo)`)
# or `load`: Kernel's are private, so the call runs the program's method and loads no file that could define anything
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { "#{name}!" }
  end
end

class Params
  def initialize(values) = @values = values
  def require(key) = @values.fetch(key)
  def load(key) = @values.fetch(key).upcase
  def method_missing(name, *args) = name.to_s
  def respond_to_missing?(name, all = false) = true
end

class Todo
  extend Macros
  def self.declare(name) = (@names ||= []) << Params.new({todo: name.to_s}).require(:todo) << Params.new({todo: name.to_s}).load(:todo)
  def self.names = @names
  attribute :title
  attribute :body
end

p Todo.new.title, Todo.new.body, Todo.names
