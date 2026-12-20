class Root
  def render(x) = x + 1
end
class Base < Root
  def render(x) = x.upcase
end
class Child < Base
  def render = :child
end
class Other
  def render = :other
end

klass = ARGV.empty? ? Child : Other
child = klass.new
source = klass.instance_method(:render)
parent = [source].first.super_method
p parent.bind_call(child, "test")
p parent.bind(child).call("hello")
p parent.super_method.bind_call(child, 6)
