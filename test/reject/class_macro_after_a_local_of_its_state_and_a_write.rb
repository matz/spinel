# spinel: reject-define-method-name
# A local holds the instance variable's object. The write between makes @list
# known again, but the later call on the local runs the program's Integer#to_s,
# which appends to it: Ruby defines title_b.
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
  x = @other
  @list = [:a]
  x.join
  make
end
p Base.instance_methods(false).sort
