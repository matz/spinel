class Integer; def to_s(*) = "I"; end
require "stringio"
class Obj
  def initialize; @n = 0; end
  def to_ary
    @n += 1
    @n == 1 ? nil : ["ARY"]
  end
  def to_s = "OBJ"
  def n = @n
end
s = StringIO.new
o = Obj.new
s.puts o
s.puts 1
p s.string
p o.n
