# split with a block takes a separator held boxed, a Regexp or a String, as
# split without a block does.
def fields(s, sep)
  r = []
  s.split(sep) { |f| r << f }
  r
end
def limited(s, sep, n)
  r = []
  s.split(sep, n) { |f| r << f }
  r
end
SEPS = ["x", /\d/, /(\d)/, nil, " ", 3]
SEPS.each do |sep|
  p fields("a1xb  c2", sep), limited("a1xb  c2", sep, 2), limited("a1xb1", sep, -1)
rescue TypeError => e
  puts e.message
end
p limited("a1b", 3, 1)

class Sep
  def to_str = "x"
end
p fields("axb", [Sep.new, 1][0])

calls = 0
pick = -> { calls += 1; SEPS[1] }
p "a1b2".split(pick.call) { |f| print f, " " }
p calls
