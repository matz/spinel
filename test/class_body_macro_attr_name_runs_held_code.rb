# A class-body macro whose define_method takes its name from a parameter
# compiles where its hook calls a builtin method of a name the program
# also makes with an attr form or an alias (`x.size` beside an
# `attr_reader :size`). A builtin of such a name may run code the program
# handed a builtin object before (an Enumerator's size, a Hash's default
# proc, an Enumerable's each): the load record asks what that code may
# do, not anything.
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { "#{name}!" }
  end
end

class Stat
  attr_reader :size, :count, :first
  def initialize(n) = @size = @count = @first = n
  def get(k) = k
  alias [] get
end

class Col
  include Enumerable
  def each = yield(2)
end

class Gen
  def gen = yield(3)
end

E = Enumerator.new(-> { 4 }) { |y| y << 1 }
G = Gen.new.to_enum(:gen)
C = Col.new

class Todo
  extend Macros
  def self.declare(name) = (@names ||= []) << [name.to_s, E.size, C.count, G.first].size
  def self.names = @names
  attribute :title
  attribute :body
end

p Todo.new.title, Todo.new.body, Todo.names
p Stat.new(5).size, Stat.new(6)[7], E.size, C.count, G.first
