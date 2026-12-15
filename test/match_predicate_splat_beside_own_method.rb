# `match?(*args)` on a receiver that is a String or a Symbol, in a class that defines
# match? itself (ActiveModel::Name delegates it so).
class Name
  attr_accessor :name
  def initialize(name) = @name = name
  def match?(*args) = name.match?(*args)
  def hit?(*args) = name.match?(*args)
  def one?(a) = name.match?(a)
end

a = Name.new("Blog::Post")
b = Name.new("x")
b.name = :name
p a.one?(/Blog/)
p a.hit?(/Blog/)
p a.match?(/Blog/)
p a.match?(/Blog/, 5)
p a.match?(/Post/, 5)
p b.match?(/na/)
p b.match?(/na/, 1)
p [a, b].map { |n| n.hit?(/a/) }
begin
  a.hit?
rescue ArgumentError => e
  puts e.class
end
begin
  a.hit?(/a/, 1, 2)
rescue ArgumentError => e
  puts e.class
end
