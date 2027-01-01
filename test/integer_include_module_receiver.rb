# spinel: int64
module Words
  PREFIX = "<"
  def words = Words.format(self)
  def marked = PREFIX + Words.format(self)
  def self.format(n) = "<#{n}>"
end
class Integer
  include Words
end
p [5, 10**30].map(&:words)
p (10**30).words
p [5, -(10**30)].map(&:marked)

module Item
  Item = :inner
  def label = Item
end
class Integer
  include Item
end
p [1, 2**70].map(&:label)
