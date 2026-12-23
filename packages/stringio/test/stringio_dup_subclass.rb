# StringIO#dup of an instance of a subclass: the copy has the subclass's
# instance variables and shares the String and position.
require "stringio"

class Sub < StringIO
  attr_reader :x
  def initialize(*a)
    super
    @x = 1
  end
end
s = Sub.new(+"q")
t = s.dup
p t.class
p t.x
p t.read
p s.pos

fz = Sub.new(+"abc").freeze
begin
  fz.dup
rescue => e
  p e.class
end
