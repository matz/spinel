# A String's scan and upto given `&pr`, typed or boxed: the block runs, as a
# written one does. between? and bytesplice given a splat of a run-time
# length. zip given a Regexp or a Proc: CRuby's TypeError.
def t
  yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end
pr = proc { |m| print m, " " }
lam = ->(m) { print m.inspect, " " }
s = String.new("hello")
b = [String.new("hello"), 1][0]
t { p s.scan(/l/, &pr) }
t { p b.scan(/l/, &pr) }
t { p b.scan(/(l)(.)/, &lam) }
t { p b.upto("hellq", &pr) }
def sc(v, &blk) = v.scan(/l/, &blk)
t { p sc(b) { |m| print m.upcase } }
t { p sc(b) }
def up(v, &blk) = v.upto("c", &blk)
t { p up([String.new("a"), 1][0]) { |v| print v } }
t { p up([String.new("a"), 1][0]).to_a }

rng = [["a", "z"], ["x", "z"], [1, 9]]
rng.each do |aa|
  t { p b.between?(*aa) }
  t { p s.between?(*aa) }
  t { p 5.between?(*aa) }
end
def btw(v, *r) = v.between?(*r)
t { p btw(3, 1, 4) }
t { p btw([3, "s"][0], 1, 4) }
t { p btw("m", "a") }

[[0, 2, "YY"], [0..1, "Z"], [0, 2, "abc", 1], [0, 2, "abc", 1, 1], [0..1, "abc", 1..1], [0]].each do |aa|
  t { p String.new("hello").bytesplice(*aa) }
  t { p [String.new("hello"), 1][0].bytesplice(*aa) }
end

t { p [1, 2].zip(/l/) }
t { p [[1, 2], 3][0].zip(pr) }
t { p b.public_send([:match?, :itself][0], /ll/) }
t { p b.public_send([:scan, :itself][0], /l/) }
