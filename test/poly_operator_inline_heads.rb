# Boxed div/mod/neg/shr answer two Integers (and two Floats) from an
# inline head; every other pair keeps the full body's semantics.
arr = [123456789, -98765, 7, "s", nil, 2.5, -0.5]
x = arr[0]
y = arr[1]
z = arr[2]
puts x / z
puts y / z
puts x % z
puts y % z
puts(-x)
puts(-y)
puts x >> 3
puts y >> 3
puts x >> 100
puts y >> 100
puts z >> -2
f = arr[5]
g = arr[6]
puts f / g
puts f % g
puts(-f)
begin
  puts x / 0
rescue ZeroDivisionError
  puts "div zero"
end
begin
  puts x % 0
rescue ZeroDivisionError
  puts "mod zero"
end
big = [2**70, 3, "s"]
b = big[0]
puts b / big[1]
puts b >> 65
puts(-b)
r = [Rational(7, 2), 2, "s"]
puts r[0] / r[1]
s = arr[3]
t = -s
puts t
puts t.frozen?
n = arr[4]
begin
  puts(-n)
rescue NoMethodError
  puts "neg nil"
end
puts "done"
