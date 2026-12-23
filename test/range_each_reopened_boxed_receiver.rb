# A value known only at run time that holds a Range walks the program's
# Range#each for the Enumerable methods Range has from Enumerable, as a
# value known to be a Range does; other values keep their own.
def read(r)
  [r.map { |x| x + 1 }, r.select { |x| x > 0 }, r.include?(2), r.sort, r.min, r.first(2),
   r.each_slice(1).to_a, r.reduce(0) { |s, x| s + x }]
end
def nilable
  r = (1..3)
  r = nil if ARGV.size > 99
  r.map { |x| x * 10 }
end
vals = [(1..3), [5, 6], nil, (4..5)]
class Range
  def each
    yield 7
    yield 1
    self
  end
end
vals.each do |v|
  next if v.nil?
  p read(v)
end
p nilable
p (1..3).map { |x| x * 2 }
