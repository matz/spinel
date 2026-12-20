# to_s with a base on a value that may be an Integer or an object of a class
# whose to_s answers an Integer: the String it answers is boxed with the
# rest of the call's answers.
class Box
  def to_s = 42
end
[Box.new, nil].each { |e| p e.method(:to_s).call }
def y = yield
p (nil; y { nil }.method(:to_s)).call

class Box2
  def to_s(b = 10) = 42
end
x = [255, Box2.new][ARGV.size]
p x.to_s(16)
p x.to_s(2)
