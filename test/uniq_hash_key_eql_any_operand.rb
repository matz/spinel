# A class with #hash and #eql? of its own is a key a uniq compares with
# any other key of its hash: its eql? takes whatever key that is, however
# the calls the program writes type it, and answers by its truth
def box(x) = x ? x : 0
class Key
  attr_reader :k
  def initialize(k)
    eql?(Integer) { |q| q } if ARGV.size > 99
    @k = k
  end
  def eql?(other) = other.is_a?(Key) && @k == other.k
  def hash = @k.hash
end
p box([1, 2, 1, 3, 2]).uniq { |n| Key.new(n) }
p [Key.new(1), Key.new(1), Key.new(2)].uniq.size

class K
  def hash = "abc".hash
  def eql?(value)
    p [:eql, value.class]
    [value]
  end
end
p [+"abc", K.new].uniq.size
p [K.new, +"abc"].uniq.size
p [K.new, K.new].uniq.size

class N
  def hash = 1
  def eql?(o) = nil
end
p [N.new, N.new].uniq.size
