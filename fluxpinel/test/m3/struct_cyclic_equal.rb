# Struct and Data that hold themselves, or each other: a pair met again inside
# its own comparison is equal
def try(l)
  puts "#{l}: #{yield.inspect}"
rescue SystemStackError, StandardError => e
  puts "#{l}: #{e.class}"
end
N = Struct.new(:v, :nxt)
def ring(v) = N.new(v, nil).tap { |n| n.nxt = n }
def pair(v, w) = N.new(v, nil).tap { |n| n.nxt = N.new(w, n) }
a, b, c = ring(1), ring(1), ring(2)
try("==") { [a == b, a == c, a != b, a != c, a == a] }
try("eql?") { [a.eql?(b), a.eql?(c)] }
try("two") { [pair(1, 2) == pair(1, 2), pair(1, 2) == pair(1, 3), pair(1, 2).eql?(pair(1, 2)), pair(1, 2).eql?(pair(1, 3))] }
try("uneven") { [a == pair(1, 1), pair(1, 1) == a, a == pair(1, 2)] }
D = Data.define(:v, :l)
def dring(v) = D.new(v, []).tap { |d| d.l << d }
try("Data ==") { [dring(1) == dring(1), dring(1) == dring(2)] }
try("Data eql?") { [dring(1).eql?(dring(1)), dring(1).eql?(dring(2))] }
# through an Array, a Hash
def via(v) = N.new(v, []).tap { |n| n.nxt << n }
def hvia(v) = N.new(v, {}).tap { |n| n.nxt[:k] = n }
try("Array") { [via(1) == via(1), via(1) == via(2), via(1).eql?(via(1)), via(1).eql?(via(2)), [via(1)] == [via(1)]] }
try("Hash") { [hvia(1) == hvia(1), hvia(1) == hvia(2), hvia(1).eql?(hvia(1)), { a: hvia(1) } == { a: hvia(1) }] }
try("hash") { [ring(1).hash == ring(1).hash, dring(1).hash == dring(1).hash, pair(1, 2).hash == pair(1, 2).hash] }
try("key") { { ring(1) => :found }[ring(1)] }
try("uniq") { [ring(1), ring(1), ring(2)].uniq.size }
try("include?") { [ring(2), ring(1)].include?(ring(1)) }
try("to_s") { [a.to_s, dring(1).inspect] }
# a member whose == leaves the comparison: the next one starts afresh
class Leaves
  def ==(o) = $how == :raise ? raise("x") : $how == :throw ? throw(:out, :thrown) : true
end
def holds(v) = N.new(Leaves.new, nil).tap { |n| n.nxt = N.new(v, n) }
p1, p2 = holds(1), holds(2)
$how = :raise
try("raise") { p1 == p2 }
$how = :throw
try("throw") { catch(:out) { p1 == p2 } }
$how = nil
try("after") { [p1 == p2, holds(3) == holds(3)] }
# a program's own ==, beside a super
class S < Struct.new(:v, :o)
  def ==(x) = ($n += 1) && super
end
$n = 0
s, t = S.new(1), S.new(1)
s.o = s; t.o = t
try("super") { [s == t, $n] }
# == inside eql? of the same pair, and eql? inside ==: each a comparison of its own
class ToEql
  def ==(o) = $l.eql?($r)
  def eql?(o) = false
end
class ToEq
  def ==(o) = false
  def eql?(o) = $l == $r
end
[N, D].each do |k|
  $l, $r = k.new(ToEql.new, 0), k.new(ToEql.new, 0)
  try("== asks eql?") { [$l == $r, $l != $r, $l.eql?($r)] }
  $l, $r = k.new(ToEq.new, 0), k.new(ToEq.new, 0)
  try("eql? asks ==") { [$l.eql?($r), $l == $r] }
end
# a program's own eql?, beside a super
class T < Struct.new(:v, :o)
  def eql?(x) = ($n += 1) && super
end
$n = 0
s, t = T.new(1), T.new(1)
s.o = s; t.o = t
try("eql? super") { [s.eql?(t), $n] }
