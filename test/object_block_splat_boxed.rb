# a method with a block that the program defines on Object, called on a boxed
# value with a splat that ends the arguments
class Object
  def step(*a) = yield(self.class, *a)
  def upto(a, b) = yield(a + b)
  def count(*a) = yield(a)
end
class Plain; end
class Mine
  def step(*a) = [:mine, yield(*a)]
end

pair = [7, 8]
[Plain.new, Mine.new, nil, :s, "s", [4, 5]].each do |v|
  p v.step(*pair) { |*z| z.size }
  p v.step(1, *pair) { |a, b, c| [b, c] }
end
[Plain.new, nil, :s].each do |v|
  p v.upto(*pair) { |a| a }
  p v.count(*pair) { |a| a.size }
  p v.count(1, *pair) { |a| a }
end
