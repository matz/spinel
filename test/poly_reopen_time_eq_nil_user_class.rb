class Foo
  def ==(o) = false
end
Foo.new
class Time
  def ==(o) = true
end
xs = [Time.at(1), 0]
p(xs[0] == nil)
