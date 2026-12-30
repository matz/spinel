class Base
  def go(v) = yield(v, 0)
  def run(v, s) = go(v, &s)
  def named = go([1, 2, 3], &:slice)
  def local = (s = :[]; go([1, 2, 3], &s))
end
class Sub < Base
  def go(v) = yield(v, 0, 2)
end
[Base.new, Sub.new].each do |o|
  p o.run("hello", :slice)
  p o.named
  p o.local
end
