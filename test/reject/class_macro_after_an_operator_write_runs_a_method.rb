# spinel: reject-define-method-name
# `@x += 1` calls the + of the object @x holds, which appends to the class's
# state by the class's name: Ruby defines title_b.
class Counter
  def +(other)
    Base.list << :b
    self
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
  @x = Counter.new
  @x += 1
  make
end
p Base.instance_methods(false).sort
