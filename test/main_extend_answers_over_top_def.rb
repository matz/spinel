def f = "top"
def h(x) = "top#{x}"
module M
  def f = "M"
  def h(x) = "M#{x}"
end
p f
p h(1)
begin
  extend M
ensure
  p 0
end
p f
p self.f
p h(2)
p [1, 2].map { |i| h(i) }
def f = "top2"
p f
module N
  def f = "N"
end
class Object
  prepend N
end
p f
