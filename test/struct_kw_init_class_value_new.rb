# A keyword_init Struct class reached through a class value (an ivar, an
# Array element, a local rebound to another class) had no `new` arm for no
# argument or for a sole Hash: the call fell to NoMethodError, or the Hash
# counted as one argument too many. CRuby builds every member nil from no
# argument and takes a sole Hash as the keywords. And a Struct taking
# positionals, given positionals and keywords through a class value, had
# no arm either: CRuby takes the keywords as its next member, a Hash.
def t; yield; rescue Exception => e; "#{e.class}: #{e.message[0, 60]}"; end
KW = Struct.new(:n, :m, keyword_init: true)
kl = [KW, 1].first
h = { n: 2 }
p t { kl.new.n }, t { kl.new({ n: 1 }).n }, t { kl.new(h).m }, t { kl.new(h).n }, t { kl.new({}).n }, t { kl.new(1) }, t { kl.new(n: 3).n }
p t { kl.new({ z: 1 }) }, t { kl.new(h, 1) }
@k = Struct.new(:name, :legs, keyword_init: true)
p t { @k.new.name }, t { @k.new({ name: "e", legs: 4 }).legs }, t { @k.new(1) }, t { @k.new(name: "x").legs }
type = Struct.new(:a, :b)
s = type.new("a", b: "b"); p s.a, s.b
type = Struct.new(:a, :b, :c)
s = type.new("a", b: "b", c: "c"); p s.a, s.b, s.c
s = type.new("a"); p s.b
# A literal Hash leaves the members it does not name nil, and takes an
# explicit nil, where another construction typed them Integer.
Counts = Struct.new(:n, :m, keyword_init: true)
typed = Counts.new(n: 1, m: 2)
counts = [Counts, 1].first
p counts.new({}), counts.new({n: nil}), counts.new({m: 5}).n, counts.new({n: 3}).n + 1, typed.n + 1
# A computed key may name any member, and its value may be nil.
key = [:n, :m].first
p counts.new({ m: 1, key => nil }), counts.new({ n: 1, [:m, :n].first => nil }).n.nil?
P = Data.define(:x, :y)
pt = P.new(x: 1, y: 2)
pk = [P, 1].first
p pk.new(**{ x: 1, [:x, :y].last => nil }), pt.x + 1
# A String key names a member too.
p counts.new({ n: 1, "n" => nil }), P.new("x" => 1, "y" => nil)
