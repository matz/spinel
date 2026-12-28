# A super from a Struct class's own each_with_index
A = Struct.new(:a, :b) do
  def each_with_index(&b) = super
end
s = A.new(1, 2)
p s.each_with_index { |x, i| p [x, i] }.equal?(s)
p s.each_with_index.to_a, s.each_with_index.map { |x, i| x * i }
begin
  s.each_with_index(3) { }
rescue ArgumentError => e
  puts e.message
end

# with a block of its own, and an answer of its own
B = Struct.new(:a, :b) do
  def each_with_index
    super { |x, i| yield x, i + 1 }
    :done
  end
end
p B.new(5, 6).each_with_index { |x, i| p [x, i] }

class C < Struct.new(:a, :b)
  def each_with_index(&b)
    puts "in"
    super(&b)
  end
end
class D < C
  def each_with_index(&b) = super
end
D.new(7, 8).each_with_index { |x, i| p [x, i] }

module M
  def each_with_index(&b) = super
end
E = Struct.new(:a) { prepend M }
E.new(9).each_with_index { |x, i| p [x, i] }

F = Struct.new(:a) do
  def each_with_index(&b) = defined?(super)
  def each(&b) = defined?(super)
end
p F.new(1).each_with_index { }, F.new(1).each { }
