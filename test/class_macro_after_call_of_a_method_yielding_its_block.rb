# A yield runs the block its def was called with, and a block argument of
# the def's own block parameter, passed on as it came, passes that block
# on: the caller's, which the caller's ask reads where it is written. When
# neither the method nor the block defines, a class-body macro after a call
# of it is expanded. Here `declare` calls Cols#each_name (a yield in a
# block) and Cols#map (`&block` passed on to Array#map) and Cols#each
# (an anonymous `&` passed on).
module Macros
  def attribute(name)
    declare(name)
    define_method(name) { name.to_s }
  end
end
class Cols
  def initialize = @names = []
  def <<(n) = (@names << n; self)
  def each_name = @names.each { |n| yield n }
  def map(&block) = @names.map(&block)
  def each(&) = @names.each(&)
end
class Todo
  extend Macros
  def self.cols = (@cols ||= Cols.new)
  def self.declare(n)
    cols << n
    seen = []
    cols.each_name { |c| seen << c }
    cols.each { |c| seen << c }
    @upcased = cols.map { |c| c.to_s.upcase }
    seen
  end
  def self.upcased = @upcased
  attribute :title
  attribute :body
end
t = Todo.new
p t.title
p t.body
p Todo.upcased
