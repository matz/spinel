# spinel: share
# A <=> that asks == again asks about the same pair only when the operand is
# the same object. 0, nil, false and 0.0 are one word in memory, and so are 1
# and true, but each is an operand of its own. A pair that is asked again is
# false at the outermost ==.
class Base
  def ==(o) = true
  def check(o) = self == o
end

# Asks == of the operand after o in its list; it is equal to the last one.
class Along < Base
  include Comparable
  attr_reader :asked
  def initialize(list)
    @list = list
    @asked = []
  end

  def place(o) = @list.index { |v| v.equal?(o) }

  def <=>(o)
    @asked << o
    i = place(o)
    return 0 if i == @list.size - 1
    check(@list[i + 1]) ? 0 : 1
  end
end

# The same, but from the last operand it goes round to the first.
class Round < Along
  def <=>(o)
    @asked << o
    check(@list[(place(o) + 1) % @list.size]) ? 0 : 1
  end
end

lists = [[0, nil], [nil, 0], [0, false], [false, 0], [nil, false], [false, nil], [0, 0.0], [0.0, 0], [nil, 0.0], [0.0, false],
         [1, true], [true, 1], [0, nil, false, 0.0]]
lists.each do |list|
  a = Along.new(list)
  b = Round.new(list)
  p [a.check(list[0]), a.asked, b.check(list[0]), b.asked]
end

# a list of one: the same operand at once
[nil, 0, false, true, :a, "s", [1]].each do |v|
  b = Round.new([v])
  p [b.check(v), b.asked.size]
end

# Past 32 frames the path is looked up by an index.
class Link < Base
  include Comparable
  attr_accessor :rest, :top
  def <=>(o)
    return rest.check(o) ? 0 : 1 if rest
    return 0 if o.nil?
    top.check(o == 8 ? 8 : nil) ? 0 : 1
  end
end

links = Array.new(40) { Link.new }
links.each_cons(2) { |a, b| a.rest = b }
links.last.top = links.first
p links.first.check(0), links.first.check(nil), links.first.check(8), links[1].check(false), links[39].check(0)
