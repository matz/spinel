# spinel: reject-define-method-name
# Another instance variable of the class is read with a core method that runs
# the program's Integer#to_s, which appends to the class's state by the class's
# name: Ruby defines title_b.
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
  @list = [:a]
  @other = [1]
  @other.join
  make
end
p Base.instance_methods(false).sort
