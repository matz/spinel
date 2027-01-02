# spinel: share
# A Struct's and a Data's == compare two members as an Array's compares two
# elements: the same object is equal before any == of its own runs, which may
# be private, count its calls or never say yes. Another object asks it.

class Tag
  attr_reader :n
  def initialize(n) = @n = n

  private

  def ==(o)
    $asked += 1
    o.is_a?(Tag) && n == o.n
  end
end
class Never
  def ==(o) = false
end
$asked = 0
def say(what, *got)
  puts "#{what}: #{got.join(" ")}, asked #{$asked}"
  $asked = 0
end

S = Struct.new(:tag)
D = Data.define(:tag)
Wide = Struct.new(:a, :tag, :b)
Keyed = Struct.new(:tag, keyword_init: true)
class Below < Struct.new(:tag)
  def ==(o) = super
end
Forward = Data.define(:tag) do
  def ==(o) = super(o)
end

one = Tag.new(1)
like = Tag.new(1)
two = Tag.new(2)

# directly
say "S same", S.new(one) == S.new(one), S.new(one) != S.new(one), S.new(one) === S.new(one)
say "S like", S.new(one) == S.new(like), S.new(one) != S.new(like), S.new(one) === S.new(like)
say "S other", S.new(one) == S.new(two), S.new(one) != S.new(two), S.new(one) === S.new(two)
say "D same", D.new(one) == D.new(one), D.new(one) != D.new(one), D.new(one) === D.new(one)
say "D like", D.new(one) == D.new(like), D.new(one) != D.new(like), D.new(one) === D.new(like)
say "D other", D.new(one) == D.new(two), D.new(one) != D.new(two), D.new(one) === D.new(two)
say "Wide same", Wide.new(1, one, "x") == Wide.new(1, one, "x"), Wide.new(1, one, "x") == Wide.new(1, one, "y")
say "Wide like", Wide.new(nil, one, :x) == Wide.new(nil, like, :x), Wide.new(0, one, 1) == Wide.new(1, like, 1)
say "Keyed", Keyed.new(tag: one) == Keyed.new(tag: one), Keyed.new(tag: one) == Keyed.new(tag: two)
say "dup", S.new(one) == S.new(one).dup, D.new(one) == D.new(one).dup

# by the super of an == of its own
say "Below", Below.new(one) == Below.new(one), Below.new(one) == Below.new(like), Below.new(one) != Below.new(two)
say "Forward", Forward.new(one) == Forward.new(one), Forward.new(one) == Forward.new(like), Forward.new(one) != Forward.new(two)

# inside an Array, a Hash and each other
say "[S] same", [S.new(one)] == [S.new(one)], [S.new(two), S.new(one)].index(S.new(two))
say "[S] like", [S.new(one)] == [S.new(like)], [S.new(two)].include?(S.new(one))
say "[D] same", [D.new(one)] == [D.new(one)], [D.new(two), D.new(one)].index(D.new(two))
say "[D] like", [D.new(one)] == [D.new(like)], [D.new(two)].include?(D.new(one))
say "{S}", { k: S.new(one) } == { k: S.new(one) }, { k: S.new(one) } == { k: S.new(like) }, { k: S.new(one) } == { k: S.new(two) }
say "{D}", { k: D.new(one) } == { k: D.new(one) }, { k: D.new(one) } == { k: D.new(like) }, { k: D.new(one) } == { k: D.new(two) }
say "S of D", S.new(D.new(one)) == S.new(D.new(one)), S.new(D.new(one)) == S.new(D.new(like))
say "S of []", S.new([one]) == S.new([one]), S.new([one]) == S.new([two])
say "when", (case S.new(one) when S.new(two) then :two when S.new(one) then :one end)

# a member that is not even equal to itself
no = Never.new
p no == no, S.new(no) == S.new(no), D.new(no) == D.new(no), [S.new(no)] == [S.new(no)], Below.new(no) == Below.new(no)
p S.new(no) == S.new(Never.new), D.new(no) == D.new(Never.new), S.new(no) != S.new(no), S.new([no]) == S.new([no])

# eql? asks no ==
say "eql?", S.new(one).eql?(S.new(one)), S.new(one).eql?(S.new(like)), D.new(one).eql?(D.new(one)), D.new(one).eql?(D.new(like))
p S.new(1) == S.new(1.0), S.new(1).eql?(S.new(1.0)), S.new(nil) == S.new(nil), S.new(nil) == S.new(false)
