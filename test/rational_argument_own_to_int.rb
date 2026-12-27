# spinel: int64
# A Rational or Complex given where an Integer is expected converts through the program's own to_int.
class Rational; def to_int = 1; end
class Complex; def to_int = 2; end

a = [5, 6, 7, 8]
p a.first(7r/2), a[7r/2], a.at(7r/2), a.rotate(7r/2), a.take(7r/2), a.fetch(7r/2), a[0, 7r/2]
p "abc" * (7r/2), "abc"[7r/2], "ab".ljust(9r/2), Array.new(7r/2, 0), Integer(7r/2), 1 << (5r/2)
p a.first(Complex(3, 0)), a[Complex(3, 0)], Integer(Complex(3, 0))
b = a.dup
b[7r/2] = 0
p b, b.insert(7r/2, 9), b.delete_at(7r/2)

# held beside a value of another class
[7r/2, Complex(3, 0), 3, 2.9].each do |x|
  p a.first(x), a[x], a.at(x), "abcd"[x], "ab" * x, Integer(x)
  p 1 << x, 256 >> x, (2**70) >> x
end
[a, "abcd"].each { |x| p x[7r/2] }

# a value of a class with no to_int
[/x/, "q", nil].each do |x|
  a.first(x)
rescue TypeError => e
  puts e.message
end

class Rational; def to_int = "x"; end
begin
  a.first(7r/2)
rescue TypeError => e
  puts e.message
end
