# A local reads nil until a write runs. A true/false, a Range, a Rational or
# a Complex local whose writes ahead of a read are all conditional started at
# false, 0..0, (0/0) or (0+0i), and the read answered that.
found = true if ARGV.include?("z")
puts "not found" if found.nil?
p found
if ARGV.size > 5
  r = (1..2)
  fr = (1.0..2.0)
  sr = ("a".."b")
  q = Rational(1, 2)
  c = Complex(1, 2)
end
p r, fr, sr, q, c

def last_even(n)
  i = 0
  while i < n
    e = i.even?
    i += 1
  end
  e
end
p last_even(0), last_even(2)

def ok(flag)
  v = true if flag
  v &&= false
  v
end
p ok(true), ok(false)

def both(c)
  if c
    x = true
  else
    x = false
  end
  x
end
p both(true), both(false)
