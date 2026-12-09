# The one parameter of an element iterator's block on an Array holds the
# Array's elements, not the Array itself. Here the rules Array's elements
# are Rules, and `rule.attribute` names Rule's reader, not the class-side
# macro `attribute` (through extend), so the macro's define_method is
# expanded.
#
# Before, the parameter also took the receiver, so a builtin call on it
# with an argument (`rule.message(...)`, a name no row covers) stored that
# argument into the rules Array. The argument is a
# class writer's value, which a computed send's argument reaches, so it
# was any class; `rule` then held every Class object, and the macro was
# refused ("define_method with a non-literal name").
module Macros
  def attribute(name, type) = define_method(name) { type }
end

class Rule
  attr_reader :attribute
  def initialize(a) = @attribute = a
  def message(t) = t.nil? ? "blank" : "set"
end

class Base
  extend Macros
  def self.rules = (@rules ||= [])
  def self.id_type = @id_type
  def self.id_type=(t)
    @id_type = t
  end
  def check = self.class.rules.map { |rule| [rule.message(self.class.id_type), rule.attribute] }
  def firsts = self.class.rules.select { |rule| rule.message(nil) == "blank" }.map { |rule| rule.attribute }
  def found = self.class.rules.find { |rule| rule.attribute == :done }&.attribute
  def each_attr
    out = []
    self.class.rules.each { |rule| out << rule.attribute }
    out
  end
  # a rest parameter takes a new Array that holds the element
  def wrapped = self.class.rules.map { |*r| r.first.attribute }
  def handle(e) = e.message
end

class Todo < Base
  attribute :title, :string
  attribute :done, :boolean
end

Todo.rules << Rule.new(:title) << Rule.new(:done)
nm = ARGV.empty? ? :handle : :other
begin
  raise "boom"
rescue => e
  p Todo.new.send(nm, e)
end
p Todo.new.title
p Todo.new.done
p Todo.new.check
p Todo.new.firsts
p Todo.new.found
p Todo.new.each_attr
p Todo.new.wrapped
