# A class-body macro whose hook calls a stored Proc, in a program that passes a method's own block on (`@items.each(&block)`)
# and reads an attribute named `method`: the passed block is the caller's, and `method` without a name makes no Method
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { "#{name}!" }
  end
end

class List
  def initialize(items) = @items = items
  def each(&block) = @items.each(&block)
  def twice(&block) = 2.times { each(&block) }
  def once(&) = each(&)
end

class Request
  attr_reader :method
  def initialize(method) = @method = method
end

UP = proc { |s| s.upcase }

class Todo
  extend Macros
  def self.declare(name) = (@names ||= []) << UP.call(name.to_s)
  def self.names = @names
  attribute :title
  attribute :body
end

p Todo.new.title, Todo.new.body, Todo.names
List.new([1, 2]).each { |x| p x }
List.new([3]).twice { |x| p x }
List.new([4]).once { |x| p x }
puts Request.new("GET").method
