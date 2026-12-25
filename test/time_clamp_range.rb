# Time#clamp takes a Range, bounded or open at either end
def t
  r = yield
  puts r.is_a?(Time) ? r.to_i : r.inspect
rescue => e
  puts "#{e.class}: #{e.message}"
end
a, b, c, d = [1, 2, 5, 9].map { |i| Time.at(i).utc }
t { c.clamp(a..b) }
t { a.clamp(b..d) }
t { c.clamp(a..d) }
t { c.clamp(..b) }
t { c.clamp(d..) }
t { c.clamp(..d) }
t { c.clamp(nil..nil) }
t { c.clamp(a...b) }
t { c.clamp(a...) }
t { c.clamp(b..a) }
t { c.clamp(1..2) }
t { c.clamp("a".."b") }
t { c.clamp(5) }
r = a..b
t { c.clamp(r) }
x = [c, 1][0]
t { x.clamp(a..b) }
t { x.clamp(r) }
t { x.clamp(..b) }
t { 5.clamp(a..b) }
t { 1.5.clamp(a..b) }
t { c.clamp(a..b).equal?(b) }
p c.clamp(a..b).year, c.clamp(a, b).to_i, 5.clamp(1..3), 5.clamp(..3), "z".clamp("a".."c")
