# A send of a computed name reaches the methods of the classes its receiver
# may hold, in the open walk of the class facts too: here only Ctl's. A
# bare send in a block takes the block's scope's self, as any bare call in
# a block does; in a block that may run under another self (instance_exec
# and its kin), the runner's receiver when the walk knows it.
#
# Before, the open walk took such a send to reach every method of the
# program, whose parameters then took what any computed send hands on:
# `err` here, which may be the Class object Todo. `taken?(rule)` then took
# Todo, the class-side macro `attribute` (through extend) became reachable
# from `rule.attribute`, and the macro's define_method was refused ("with a
# non-literal name").
module Macros
  def attribute(name, type) = define_method(name) { type }
end

class Rule
  attr_reader :attribute
  def initialize(a) = @attribute = a
end

class Base
  extend Macros
  def self.rules = (@rules ||= [])
  def valid? = self.class.rules.all? { |rule| taken?(rule) }
  def taken?(rule) = rule.attribute == :title
end

class Todo < Base
  attribute :title, :string
end
Todo.rules << Rule.new(:title)

class Handler
  attr_reader :m
  def initialize(m) = @m = m
end

class Ctl
  def run(hs, err) = hs.each { |h| send(h.m, err) }
  def run_one(h, err) = send(h.m, err)
  def oops(e) = p(e)
end

class Conf
  def take(x) = p(x.name)
end

class App
  # the block runs with the Conf as self: its send reaches Conf#take
  def go(nm) = Conf.new.instance_exec { send(nm, Todo) }
end

Ctl.new.run([Handler.new(:oops)], Todo)
Ctl.new.run_one(Handler.new(:oops), Base)
App.new.go(ARGV.empty? ? :take : :nope)
p Todo.new.title
p Todo.new.valid?
