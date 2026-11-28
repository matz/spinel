class Base
  def self.make(xs) = new(*xs)
  def initialize(a = fallback, b = fallback) = (@sum = a + b)
  def fallback = 0
end
class Child < Base
  def self.make(xs) = super
  def initialize(a, b) = (@sum = a + b)
end
begin
  puts Child.make([2, 3]).class
rescue ArgumentError => error
  puts "#{error.class}: #{error.message}"
end
