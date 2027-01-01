require 'stringio'
def splice(x)
  a = [:s, 0]
  a[1..1] = x
  p a[1].equal?(x) ? :original : a
end
x = StringIO.new
splice(x)
class StringIO
  def to_ary = [2, 3]
end
splice(x)
