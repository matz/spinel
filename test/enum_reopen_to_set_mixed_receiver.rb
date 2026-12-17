# A program's Enumerable#to_set is called on a receiver that may be of
# more than one type, as on one of a single type: a Range (whose own
# to_set calls super when bounded), an Array or a Hash.
module Enumerable
  def to_set(*a) = "mine:#{first.inspect}"
end
x = ARGV.empty? ? 1..2 : [3]
p x.to_set
y = ARGV.empty? ? [1] : 1..2
p y.to_set
z = (ARGV.empty? ? 1..2 : "s")
p z.to_set
n = (if ARGV.size < 100 then 1..2 end)
p n.to_set
f = (if ARGV.size < 100 then 1.0..2.0 else "s" end)
p f.to_set
h = ARGV.empty? ? {a: 1} : [1]
p h.to_set
s = (if ARGV.size < 100 then "a".."c" else 1 end)
p s.to_set
