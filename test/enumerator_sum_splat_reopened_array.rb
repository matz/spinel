# sum(*a) with a break counts its arguments itself, whatever a program makes of Array's size and empty?
class Array
  def empty? = false
  def size = 99
end
e = [1, 2, 3].each
a = [10]
p e.sum(*a) { |x| break :b if x > 5; x }
p e.sum(*a.first(0)) { |x| break :b if x > 1; x }
begin
  e.sum(*[1, 2, 3].first(2)) { |x| break :b if x > 5; x }
rescue ArgumentError => x
  puts x.message
end
