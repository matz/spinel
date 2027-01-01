require 'stringio'
class StringIO
  def to_ary = [1]
end
def splice(x)
  a = [:s, 0]
  a[1, 1] = x
  p a
end
x = StringIO.new
splice(x)
class StringIO
  def to_ary = [2, 3]
end
splice(x)
