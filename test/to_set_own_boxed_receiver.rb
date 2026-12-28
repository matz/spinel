# A class's own to_set answers for its object where the receiver may be of
# other classes too; the others keep Enumerable's.
class Own
  def to_set = :own
end
class Block
  def to_set
    yield 3
  end
end
class Reader
  attr_reader :to_set
  def initialize = @to_set = 4
end
class List < Array
  def to_set = size
end
class Walk
  include Enumerable
  def each
    yield 1
    yield 1
  end
end
class Walk2 < Walk
  def to_set = :walk2
end
class Hidden
  private def to_set = 0
end

[Own.new, [1, 1], { 1 => 2 }, 1..2, [2].each, Set[7]].each { |x| p x.to_set }
[Reader.new, List[5, 5], Walk.new, Walk2.new].each { |x| p x.to_set }
[Walk.new, Walk2.new].each { |x| p x.to_set }
k = 2
[Block.new, [1, 2]].each { |x| p x.to_set { |e| e + k } }
p [Own.new, [1, 1]].map(&:to_set)
[Hidden.new, 1, nil].each do |x|
  x.to_set
rescue NoMethodError => e
  puts e.message
end
[Own.new, nil, [3]].each { |x| p x&.to_set }
n = 0
pick = -> { n += 1; [Own.new, [1]][n - 1] }
p pick.call.to_set, pick.call.to_set, n
