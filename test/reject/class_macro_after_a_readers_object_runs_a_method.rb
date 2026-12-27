# spinel: reject-define-method-name
# The class's own reader gives the instance variable's object, and the core
# method called on it runs the program's Integer#to_s, which appends to the
# class's state by the class's name: Ruby defines title_b.
class Integer
  def to_s
    Base.list << :b if Base.list.size < 3
    "1"
  end
end
module Macros
  def make
    define_method(@list.size > 1 ? "title_b" : "title_a") { 1 }
  end
end
class Base
  extend Macros
  def self.list = @list
  def self.other = @other
  @list = [:a]
  @other = [1]
  other.join
  make
end
p Base.instance_methods(false).sort
