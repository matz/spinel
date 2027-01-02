# ...and its own count of the values is not the program's Integer#<
class Integer
  def <(other) = false
end
class K
  extend Enumerable
  def self.each(step: 1)
    yield 1
    yield 1 + step, 3
  end
end
K.reverse_each { |x| p x }
K.send(:reverse_each) { |x| p x }
