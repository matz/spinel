# A class-body macro whose hook reaches a class's own `load` compiles in a program that mixes Comparable or Enumerable
# in (here in another class and in the class itself): neither has a `load` that could stand ahead of the class's
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { "#{name}!" }
  end
end

class Coder
  include Enumerable
  def load(source) = source.reverse
  def load_file(path) = load(path)
  def each = yield(load("cba"))
end

class Sub < Coder
  prepend Comparable
  def require(name) = name.upcase
  def fetch(name) = self.require(name)
end

class Temp
  include Comparable
  attr_reader :degrees
  def initialize(degrees) = @degrees = degrees
  def <=>(other) = degrees <=> other.degrees
end

class Todo
  extend Macros
  def self.declare(name) = (@names ||= []) << Sub.new.load_file(name.to_s) << Sub.new.fetch(name.to_s)
  def self.names = @names
  attribute :title
  attribute :body
end

p Todo.new.title, Todo.new.body, Todo.names
p Coder.new.to_a, Temp.new(1) < Temp.new(2)
