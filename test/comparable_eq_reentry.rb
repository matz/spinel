# Comparable#== is CRuby's cmp_equal: the same object is equal without a
# call, a `<=>` that asks == of the same pair again makes the outermost ==
# of that pair false (it no longer overflows the stack), and a `<=>` answer
# that is no number is read as rb_cmpint reads it.
class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o)
    return 0 if self == o
    n <=> o.n
  end
end
a = V.new(1)
p a == a, V.new(1) == V.new(1), V.new(1) != V.new(1)
p V.new(1) < V.new(2), V.new(2) > V.new(1), V.new(1) <= V.new(1)
p [V.new(3), V.new(1), V.new(2)].sort.map(&:n), [V.new(2), V.new(5)].max.n

# != inside <=>, and an ensure the unwind passes runs; a rescue does not
# catch it
$log = []
class W
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o)
    begin
      return 0 unless self != o
    rescue StandardError
      $log << :rescued
    ensure
      $log << :ensure
    end
    n <=> o.n
  end
end
p W.new(1) == W.new(1), W.new(1) == W.new(2)
p $log

# the pair asked the other way round, inside
class X
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o)
    return 0 if o == self
    n <=> o.n
  end
end
p X.new(1) == X.new(1), X.new(1) < X.new(2)

# a `<=>` answer that is no number
class R
  include Comparable
  def initialize(r) = @r = r
  def <=>(o) = @r
end
[0, 1, -1.5, nil, "x", :s, true].each do |r|
  begin
    p [R.new(r) == R.new(r), R.new(r) != R.new(r)]
  rescue => e
    puts "#{e.class}: #{e.message}"
  end
end
begin
  p [R.new("x"), R.new("x")].sort
rescue => e
  puts "#{e.class}: #{e.message}"
end
begin
  p R.new(:s) < R.new(:s)
rescue => e
  puts "#{e.class}: #{e.message}"
end

# a `<=>` made by an alias of a method that asks == again
class AliasedCmp
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def order(o)
    return 0 if self == o
    n <=> o.n
  end
  alias <=> order
end
p AliasedCmp.new(1) == AliasedCmp.new(1), AliasedCmp.new(1) < AliasedCmp.new(2)

# a `<=>` that always answers a String, a Symbol or true, through sort
class StrCmp
  include Comparable
  def <=>(o) = "x"
end
class SymCmp
  include Comparable
  def <=>(o) = :s
end
class TrueCmp
  def <=>(o) = true
end
[[StrCmp.new, StrCmp.new], [SymCmp.new, SymCmp.new], [TrueCmp.new, TrueCmp.new]].each do |pair|
  begin
    p pair.sort
  rescue => e
    puts "#{e.class}: #{e.message}"
  end
end
