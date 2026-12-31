# A splat of a list written in the program with more than eight elements gives a builtin that many arguments, as a shorter
# one does: too many raise the ArgumentError of the method's own counts, and a method that takes any number gets them all.
def e
  p yield
rescue ArgumentError, TypeError => x
  puts "#{x.class}: #{x.message}"
end

class Own
  def index(x, *rest) = [x, rest.size]
  def fetch(a, b = 2) = [a, b]
end

nine = [1, 2, 3, 4, 5, 6, 7, 8, 9]
most = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24]
h = { 1 => 2 }
l = [3, 4]
s = "abc"

e { h.fetch(*nine) }
e { h.key?(*nine) }
e { l.sum(*nine) }
e { l.index(*nine) }
e { l.include?(*most) }
e { l.first(*nine) }
e { s.center(*nine) }
e { s.sub(*nine) }
e { 7.gcd(*nine) }
e { 7.clamp(*most) }
e { 2.5.round(*nine) }
e { Math.sqrt(*nine) }
e { Math.hypot(*most) }
e { String(*nine) }
e { sleep(*nine) }
e { nil.to_a(*nine) }
e { :a.length(*nine) }
e { h.fetch(*[1, 2, 3, 4, 5, 6, 7, 8, 9]) }
e { h.fetch(0, *nine) }

# with a block: a value that is no block is refused before the count
bad = ARGV.size
e { h.fetch(*nine) { 0 } }
e { h.fetch(*nine, &bad) }
e { l.sum(*nine, &bad) }

# any number of arguments
e { l.dup.push(*nine) }
e { l.dup.push(0, *most) }
e { l.values_at(*nine) }
e { l.dup.insert(*nine) }
e { h.values_at(*most).size }
e { s.start_with?(*%w[x y z x y z x y z a]) }
e { File.join(*%w[a b c d e f g h i j]) }

# the program's own methods of the names
o = Own.new
e { o.index(*nine) }
e { o.index(*most) }
e { o.fetch(*nine) }
