# match with a block on an instance of a String subclass: a String pattern did
# not compile, and a start position was not read.
class Text < String; end
class Deep < Text; end
class Own < String
  def match(*a) = [:own, a.size]
end

t = Text.new("abab")
p t.match("b") { |m| m[0] }
p t.match("z") { 1 }
p t.match("b", 2) { |m| m.begin(0) }
p t.match(/b/) { |m| m.begin(0) }
p t.match(/b/, 2) { |m| m.begin(0) }
p t.match(/z/, 2) { |m| m.begin(0) }
p Deep.new("xyx").match("x", 1) { |m| [m.begin(0), m[0]] }
p Own.new("a").match("a") { 1 }

def each_hit(s, &b) = s.match("a", 1, &b)
p each_hit(t) { |m| m.begin(0) }
p t.match("b")[0]
r = t.match("a") { |m| next m.end(0) }
p r

# the block is match's own: a `then` of the program's MatchData is not asked
class MatchData
  def then = :mine
end
p t.match("a") { |m| m[0] }
p "a".match("a") { |m| m[0] }
p "a".match("a").then { 1 }
