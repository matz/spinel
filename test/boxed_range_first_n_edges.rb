# spinel: int64
# Range#first(n) on a boxed Integer Range answers as the typed one: counted
# at either end of the word (the walk to last + 1 wrapped there), and a count
# past what an Array holds is "array size too big" however few the range
# has, raised before the range is iterated.
def a(x) = x
def b(x) = x
def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
t { a((0..9223372036854775807)).first(b(3)) }
t { a((9223372036854775805..9223372036854775807)).first(b(5)) }
t { a((-9223372036854775808..9223372036854775807)).first(b(2)) }
t { a((-9223372036854775808..-9223372036854775807)).first(b(5)) }
t { a((1...5)).first(b(9223372036854775807)) }
t { a((1..0)).first(b(9223372036854775807)) }
t { a((1..5)).first(b(1152921504606846976)) }
t { a((1..5)).first(b(2)) }
t { a((1..5)).first(b(-1)) }
t { a((1.0..2.0)).first(b(9223372036854775807)) }
t { a((1..)).first(b(9223372036854775807)) }
t { a((1..)).first(b(3)) }
t { a(("a".."c")).first(b(9223372036854775807)) }
t { (1..0).first(b(9223372036854775807)) }
t { (1..5).first(b(1152921504606846976)) }
t { (0..9223372036854775807).first(b(3)) }
