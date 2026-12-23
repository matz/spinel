# Comparable#clamp on an object asks <=> alone, in the order of CRuby, and
# reads the values that a Range holds.

def t(name)
  print name, ": "
  p yield
rescue StandardError => e
  puts "#{e.class}: #{e.message.gsub(/#<\w+:0x\h+[^>]*>/, "obj")}"
end

# bounds that have <=> and no operator of Comparable
class B
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def inspect = "B#{n}"
end
class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o)
    $calls << "V#{n}<=>#{o.inspect}"
    n <=> o.n
  end
  def inspect = "V#{n}"
end
def calls(name)
  $calls = []
  t(name) { yield }
  puts "  #{$calls.join(' ')}"
end
$calls = []
[[0, "below"], [1, "at lo"], [2, "inside"], [3, "at hi"], [5, "above"]].each do |n, name|
  calls("#{name}, two") { V.new(n).clamp(B.new(1), B.new(3)) }
  calls("#{name}, range") { V.new(n).clamp(B.new(1)..B.new(3)) }
end
calls("reversed") { V.new(5).clamp(B.new(3), B.new(1)) }
calls("reversed range") { V.new(5).clamp(B.new(3)..B.new(1)) }
calls("endless") { V.new(5).clamp(B.new(1)..) }
calls("beginless") { V.new(5).clamp(..B.new(3)) }
calls("open both") { V.new(5).clamp(nil..nil) }
calls("exclusive") { V.new(5).clamp(B.new(1)...B.new(3)) }
calls("exclusive endless") { V.new(5).clamp(B.new(1)...) }
calls("exclusive beginless") { V.new(5).clamp(...B.new(3)) }

# <=> of the bounds, and of the receiver, may answer nil
class N
  include Comparable
  def initialize(k, answers) = (@k, @answers = k, answers)
  attr_reader :k
  def <=>(o)
    $calls << "#{k}<=>#{o.k}"
    @answers[o.k]
  end
  def inspect = "N#{k}"
end
def n(k, answers = {}) = N.new(k, answers)
calls("bounds nil") { n(:r).clamp(n(:lo, hi: nil), n(:hi)) }
r = -> { n(:r, lo: 0, hi: nil) }
calls("zero with lo, range") { r.().clamp(n(:lo, hi: -1)..n(:hi)) }
calls("zero with lo, two") { r.().clamp(n(:lo, hi: -1), n(:hi)) }
calls("nil with lo") { n(:r).clamp(n(:lo, hi: -1), n(:hi)) }
calls("nil with hi") { n(:r, lo: 1).clamp(n(:lo, hi: -1), n(:hi)) }

# a result that is no Integer is read with > and <, as CRuby reads it
class S
  def initialize(s) = @s = s
  def >(o)
    $calls << "S#{@s}>"
    @s > o
  end
  def <(o)
    $calls << "S#{@s}<"
    @s < o
  end
end
class W
  include Comparable
  def initialize(n) = @n = n
  attr_reader :n
  def <=>(o) = S.new(n <=> o.n)
  def inspect = "W#{n}"
end
calls("float-like result") { W.new(5).clamp(W.new(1), W.new(3)) }
class Big
  include Comparable
  def initialize(n) = @n = n
  attr_reader :n
  def <=>(o) = (n - o.n) * (1 << 70)
  def inspect = "Big#{n}"
end
calls("Bignum result") { Big.new(5).clamp(Big.new(1), Big.new(3)) }

# one argument that is no Range
[nil, true, false, 3, "s", :s, 1.5, [1]].each do |a|
  t("argument #{a.inspect}") { V.new(1).clamp(a) }
end

# a Range with begin, end and exclude_end? of the program
class Range
  def begin = raise("own begin")
  def end = raise("own end")
  def exclude_end? = raise("own exclude_end?")
end
calls("a reopened Range") { V.new(5).clamp(B.new(1)..B.new(3)) }
