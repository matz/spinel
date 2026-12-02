# Marshal.load is Marshal's own method, not Kernel#load: it loads no file,
# and the runtime's loader runs none of the program's code (it allocates
# the object and sets its instance variables). So a call of a method that
# calls it (as Date._load does) does not keep a class-body macro after it
# from being expanded. Marshal.restore and ::Marshal.load are the same.
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { "#{name} #{@v}" }
  end
end
class Point
  def initialize(x) = @x = x
  attr_reader :x
end
class Todo
  extend Macros
  def self.copy(o) = Marshal.load(Marshal.dump(o))
  def self.declare(n) = (@names ||= []) << copy(Point.new(n)).x
  def self.names = @names
  def initialize = @v = 1
  attribute :title
  attribute :body
end
class Note
  extend Macros
  def self.declare(n) = (@names ||= []) << ::Marshal.load(Marshal.dump(n)) << Marshal.restore(Marshal.dump(n.to_s))
  def self.names = @names
  def initialize = @v = 2
  attribute :text
end
p Todo.new.title, Todo.new.body, Todo.names
p Note.new.text, Note.names
