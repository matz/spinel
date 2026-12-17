# A class-body macro whose helper calls `%`, in a program that subclasses
# Numeric. The subclass loads builtins/numeric.rb, whose `alias % modulo`
# copies the def above it: the file is a boot library's, which runs ahead of
# the program's first statement, so that def has run.
class Degrees < Numeric
  def initialize(v) = @v = v
  def to_f = @v.to_f
end

module Macros
  def attribute(name)
    declare(name.to_s)
    define_method(name) { name.to_s }
  end
end

class Base
  extend Macros
  def self.names = (@names ||= [])
  def self.declare(name) = names << (name.size % 2 == 0 ? name : name + "!")
end

class Todo < Base
  attribute :title
  attribute :done
end

p Todo.names
p Todo.new.title, Todo.new.done
p Degrees.new(90).to_f
