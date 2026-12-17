# A yielding initialize with a later version gets a version entry, and a
# `new` that forwards a `&block` runs it through an argument-specific entry
# whose proc form is a function apart from the table method's clone.
class Bag
  def initialize(xs = nil)
    @xs = []
    xs.each { |x| @xs << (block_given? ? yield(x) : x) } if xs
  end
  def xs = @xs
  # spelled as the clone of initialize's replaced version is: the clash resolver must move one
  def initialize_pf_redef1 = :own
end

if ARGV.size > 5
  class Bag
    def initialize(xs = nil)
      @xs = [:redef]
    end
  end
end

def fw(x, &block) = Bag.new(x, &block)

def m(x, &block)
  r = fw(x)
  s = fw(x) { |e| e * 10 }
  [r.xs, s.xs, block ? block.call : :none]
end

p m([1, 2]) { :outer }
p [1].map { |y| fw([y]).xs }
p fw([3]) { |e| e + 1 }.xs
p Bag.new.initialize_pf_redef1

# ... and one spelled as the entry's clone would be
class Bag
  def initialize_entry_pf = :own_entry
end
p Bag.new.initialize_entry_pf
