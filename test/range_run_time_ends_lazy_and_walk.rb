# A Range whose ends the run time decides: a lazy chain over it that a variable
# holds, and the walk of one that ends in a Rational.
$m = 0
def beg(x)
  $m += 1
  x == 0 ? 2 : "b"
end
z = (beg(0)..).lazy.map { |i| i * 2 }
p z.first(2), $m
v = (beg(0)..6).lazy.select { |i| i.even? }
p $m, v.to_a, v.first(1), $m
s = (beg(1).."e").lazy.map { |i| i * 2 }
p s.to_a, s.first(2)
def lo(x) = x == 0 ? -3 : "b"
def hi(x) = x == 0 ? -5r / 2 : x == 1 ? 1 : 2.5
def try
  p yield
rescue => e
  p e.class
end
try { (lo(0)..hi(0)).to_a }
try { (lo(0)..hi(1)).map { |i| i } }
try { (lo(0)..hi(2)).to_a }
try { (lo(1)..hi(0)).to_a }
b = [1, nil][1]
try { (b..5r / 2).to_a }
def one(x) = x == 0 ? 1 : "b"
c = one(0)
p (c..5r / 2).sum
(c..7r / 2).each { |i| p i }
p (c..5r / 2).map { |i| i * 2 }
def two
  $m += 1
  2
end
$m = 0
w = (two..).lazy.select(&:odd?)
p w.first(2), $m
