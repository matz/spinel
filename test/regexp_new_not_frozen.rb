# A Regexp literal is frozen; one that Regexp.new, compile or union builds is
# not, until it is frozen.
r = Regexp.new("b")
p /a/.frozen?, /a#{r.source}/.frozen?
p r.frozen?, Regexp.new("c", 1).frozen?, Regexp.compile("d").frozen?
p Regexp.new(/e/).frozen?, Regexp.new(r).frozen?

p Regexp.union.frozen?, Regexp.union([]).frozen?
p Regexp.union("a").frozen?, Regexp.union("a", "b").frozen?
p Regexp.union(["a"]).frozen?, Regexp.union(["a", "b"]).frozen?
p Regexp.union(/a/).frozen?, Regexp.union([/a/]).frozen?
p Regexp.union(/a/, "b").frozen?

R = Regexp.new("f")
G = Regexp.union("g", "h")
p R.frozen?, G.frozen?, R.match?("f"), G.match?("h")

def state(re) = re.frozen?
p state(r), state(/f/)

x = [r, /z/, 1][ARGV.size]
y = [/z/, r, 1][ARGV.size]
p x.frozen?, y.frozen?
p [r, /y/].map(&:frozen?)

p r.freeze.frozen?, r.frozen?, x.frozen?, state(r)

s = [Regexp.new("s"), 1][ARGV.size]
s.freeze
p s.frozen?
p r.match?("abc"), r.source, r.inspect

S = Regexp.new("t").freeze
t = Regexp.new("u")
v = t.freeze
p S.frozen?, t.frozen?, v.frozen?, t.equal?(v)
