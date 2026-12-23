# spinel: int64
("a".."c").each do |s, *tail|
  p s, tail
  tail << :seen
end
("a"..).each_entry { |*all| p all; break if all.first == "b" }
("a".."f").step(2) { |s, missing, *tail| p s, missing, tail }
(:a..:c).step(1) { |*all| p all }
[(:a..:c), 1].first.step(2) { |s, *tail| p s, tail }

class Point
  include Comparable
  attr_reader :n
  def initialize(n)
    @n = n
  end
  def <=>(other)
    n <=> other.n
  end
  def +(step)
    Point.new(n + step)
  end
  def succ
    self + 1
  end
  def to_ary
    [n, n + 10, n + 20]
  end
end

(Point.new(1)..Point.new(3)).step(2) { |x, *tail| p x, tail }
(Point.new(1)..Point.new(2)).each { |*all| p all.first.n }
(Point.new(1)..Point.new(2)).each { |x, y| p x, y }
(Point.new(1)..Point.new(3)).step(2) { |x,| p x }

# Defaults and posts are bound before the first body assignment.
("a".."b").each { |value, key: 1r| p key; key = 1 }
("a".."b").each_entry { |*tail, unused, key: []| p tail, key; key = 1 }
(:a..:b).each { |value, key: {}| p key; key = 1 }
