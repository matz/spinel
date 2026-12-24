class A
  def initialize(x = 1) = (@x = x)
  def x = @x
  def w = @w
end
def mk = A.new
pre = mk
class A
  def initialize(x = 2.5) = (@x = x; @w = "w")
end
post = mk
p pre.x, post.x, pre.w, post.w
