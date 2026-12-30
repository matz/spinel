# A splat of a local whose one write may not have run spreads what the local holds then: nothing where it is nil.
def m(*r) = r.size
if ARGV.size > 3
  a = [1, 2, 3, 4, 5, 6, 7, 8, 9]
  b = [1, 2]
end
p m(*a), m(*b)
p [5].first(*b)
p [5].first(*a)

# sure to have run: in the same branch, ahead of a block, as a write's value
if ARGV.empty?
  d = [1, 2]
  p [3, 4, 5].slice(*d)
  1.times { p [3, 4, 5].slice(*d) }
end
e = (g = [0, 2])
p [3, 4, 5].slice(*g), e.size
(ARGV.size > 3 and h = [2])
p [3, 4, 5].first(*h)

# two writes in a branch, and a list set to nil
if ARGV.size > 3
  x = [1, 2]
  x = [3]
end
p [5].first(*x)
p [5, 6].first(*x) if x
y = [0, 2]
y = nil if ARGV.empty?
p [5].first(*y)
i = 0
while i < 2
  z = [2] if i == 1
  p [5, 6, 7].first(*z)
  i += 1
end

# written in the condition of an if or unless: sure to have run in either branch
if (q = %w[a b c d e f g h])
  p "abc".start_with?("z", *q)
end
unless (q2 = [1, 2]).nil?
  p [3, 4, 5].slice(*q2)
end
if q3 = %w[z y x w v u t a]
  p "abc".start_with?("q", *q3)
end

# the list is another variable's too, which adds to it
b9 = (a9 = %w[x x x])
b9 << "a"
p "abc".start_with?(*a9)
b10 = [(a10 = [0])]
b10[0] << 2
p [3, 4, 5].slice(*a10)
b11 = begin
  a11 = %w[x x x x x x]
end
b11 << "a"
p "abc".start_with?(*a11)
b12 = if ARGV.empty? then (a12 = [0]) else (a12 = [1]) end
b12 << 2
p [3, 4, 5].slice(*a12)
begin
  a13 = %w[a b c d e f g h]
end
p "abc".start_with?("z", *a13)
b14 = begin
  begin
    a14 = [0]
  end
end
b14 << 2
p [3, 4, 5].slice(*a14)
if begin
  raise "x" if ARGV.empty?
  a15 = %w[x x a]
rescue
  true
end
  p "abc".start_with?(*a15)
end
