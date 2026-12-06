# A poly receiver's `min` / `max` with a block, where a class of the
# program has the name only as a reader: the dispatch opens for the
# reader and hands the block to the builtin arm as a proc, so what the
# block reads from the enclosing method has to live where the proc can
# reach it.
class Range3
  attr_reader :min, :max
  def initialize(lo, hi)
    @min = lo
    @max = hi
  end
end

def least(r, &b)
  b ? r.min(&b) : r.min
end

def most_by(r, k)
  r.max { |a, c| k.call(a, c) }
end

def count_cmp(r)
  n = 0
  m = r.min { |a, c| n += 1; a <=> c }
  [m, n > 0]
end

src = ARGV.size > 9 ? Range3.new(1, 2) : [5, 2, 9]
p least(src)
p least(src) { |a, c| c <=> a }
p most_by(src, ->(a, c) { c <=> a })
p count_cmp(src)

# the same through a bound Method looked up by a name only the run time knows
def params_of(record, subject)
  record.method(subject).parameters
end
names = ARGV.size > 9 ? [:size] : [:min, :max]
names.each do |nm|
  p [nm, params_of(src, nm)]
  p src.method(nm).call { |a, c| c <=> a }
end

r = Range3.new(3, 7)
p [r.min, r.max]
