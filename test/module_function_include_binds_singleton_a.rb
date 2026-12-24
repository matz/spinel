module U
  module_function
  def a(x) = x + 1
  def b(x) = a(x) * 2
end
class H; include U; def t = b(3); end
def U.a(x) = 100
p H.new.t
p U.b(3)
