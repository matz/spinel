# A class-body macro whose hook reaches a class's own `load` compiles in a program that mixes in Comparable or Enumerable
# and opens it too, by itself or through a `clamp` (written in builtins/comparable.rb): what the module then holds is the
# program's
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { "#{name}!" }
  end
end

module Comparable
  def twice = [self, self]
end

module Enumerable
  def load(source) = "Enumerable #{source}"
end

module Units
  module Comparable
    def unit = "own"
  end

  class Length
    include Comparable
  end
end

class Coder
  include Enumerable
  def load(source) = source.reverse
  def load_file(path) = load(path)
  def each = yield(load("cba"))
end

class Sub < Coder
  prepend Enumerable
end

class Temp
  include Comparable
  attr_reader :degrees
  def initialize(degrees) = @degrees = degrees
  def <=>(other) = degrees <=> other.degrees
end

def limit(value) = value.clamp(0, 40)

class Todo
  extend Macros
  def self.declare(name) = (@names ||= []) << Coder.new.load_file(name.to_s) << Sub.new.load_file(name.to_s)
  def self.names = @names
  attribute :title
  attribute :body
end

p Todo.new.title, Todo.new.body, Todo.names
p Coder.new.to_a, Sub.new.to_a
p Temp.new(1) < Temp.new(2), Temp.new(3).twice.size, Units::Length.new.unit
p limit(50), limit(-1.5), limit(7)
