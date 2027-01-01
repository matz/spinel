# The walks of Enumerable that answer their receiver answer the class that extends it.
class Three
  extend Enumerable
  def self.each
    yield 3
    yield 1
    yield 2
    self
  end
end

p Three.each_slice(2) { |x| p x }
p Three.each_cons(2) { |x| p x }
p Three.each_with_index { |x, i| p [x, i] }
p Three.each_entry { |x| p x }
p Three.reverse_each { |x| p x }

# without a block, or with a break, the answer is as ever
p Three.each_slice(2).to_a
p Three.each_with_index.map { |x, i| x * i }
p Three.each_cons(2) { |x| break x }

# a subclass answers itself
class Sub < Three; end
p Sub.each_slice(2) { |x| x }

module Four
  extend Enumerable
  def self.each = yield(4)
  def self.go = each_entry { |x| p x }
end
p Four.go

# a block handed on, given or not
def back(&b) = Three.reverse_each(&b)
p back { |x| x }
p back.to_a

# the class as a value
[Three, [7, 8]].each do |t|
  p t.each_slice(1) { |x| x }
  p t.each_with_index { |x, i| x }
end
