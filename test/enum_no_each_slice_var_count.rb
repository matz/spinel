# A blockless each_slice(n) / each_cons(n) with a count in a variable, on an
# Enumerable with no each: the count is checked and an Enumerator answered.
class Box
  include Enumerable
end
n = 2
e = Box.new.each_slice(n)
p e.class
p e.inspect.include?("each_slice(2)")
m = 3
p Box.new.each_cons(m).class
z = 0
p((Box.new.each_slice(z) rescue $!))
p((Box.new.each_cons(z - 1) rescue $!))
p((e.to_a rescue $!.class))
class Full
  include Enumerable
  def each
    yield 1; yield 2; yield 3
  end
end
p Full.new.each_slice(n).to_a, Full.new.each_cons(n).to_a
$k = 0
def cnt = ($k += 1; 2)
p Box.new.each_slice(cnt).class, $k
