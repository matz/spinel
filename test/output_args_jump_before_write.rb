# puts, print, p and pp evaluate every argument before writing any: a later
# argument that leaves the call by next, break, redo or return writes nothing.
[1].each { puts(1, (next; 2)) }
[1].each { print(1, (next; 2)) }
[1].each { p(:a, (next; 2)) }
[1].each { pp(:a, "b", (next; 2)) }
[1, 2].each { |i| puts(i, (next if i == 1; i * 10)) }
r = [1, 2].each { |i| puts(:x, (break :early; 2)) }
p r
n = 0
[1].each do
  n += 1
  print(n, (redo if n < 3; "\n"))
end
def m
  puts(:m, (return :left; 2))
end
p m
x = [3].map { |i| p(i, (next :skipped; 2)) }
p x
