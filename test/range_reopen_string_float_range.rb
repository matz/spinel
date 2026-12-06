# A method the program defines in Range runs for a Range of Strings or
# Floats too, typed or boxed, beside an Integer Range: the reopening's
# methods then take self boxed.
class Range
  def span
    "#{first}-#{last}"
  end

  def twice
    map { |x| x * 2 }
  end

  def has?(x)
    include?(x)
  end

  def each_pair_up
    each { |x| yield x, x }
    self
  end

  def width
    last - first
  end

  def kind
    self.class
  end

  def ends
    [self.begin, self.end]
  end

  def loose?
    exclude_end?
  end
end

p ("a".."c").span
p ("a".."c").twice
p ("a".."c").has?("b")
p ("a".."c").has?("z")
p (1..3).span
p (1..3).twice
p (1..3).has?(5)
p (1.5..3.0).span
p (1.5..3.0).has?(2)
p (1.5..3.0).width
p (1..4).width
("a".."b").each_pair_up { |x, y| puts x + y }
(1..2).each_pair_up { |x, y| puts x + y }
p ("a".."c").kind
p ("a"..."c").loose?
p (1..2).loose?
p ("x".."z").ends
p (1..3).ends
r = "d".."f"
p r.span
s = 2..5
p s.span
t = (1.0..2.0)
p t.ends
x = [("a".."c"), (1..3), (1.5..2.5)][ARGV.size]
p x.span
y = [("a".."c"), (1..3), (1.5..2.5)]
y.each { |r| p r.span }
y.each { |r| p r.has?(2) }
def sp(r) = r.span
p sp("k".."m")
p sp(4..6)
