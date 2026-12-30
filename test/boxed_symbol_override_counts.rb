class Base
  def go(v) = yield(v, 0)
  def run(v, s) = go(v, &s)
end
class Sub < Base
  def go(v) = yield(v, 0, 2)
end
names = [:[], :slice, 0]
[Base.new, Sub.new].each do |o|
  p o.run([1, 2, 3], names[0])
  p o.run("hello", names[1])
end
