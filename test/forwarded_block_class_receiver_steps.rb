# A block handed on (`&b`) to a method of a class that includes Enumerable
# takes every value its each yields, beside other receivers.
class Two
  include Enumerable
  def each
    yield 1, 2
    yield 3, 4
    :done
  end
end
def mapped(r, &b) = r.map(&b)
def kept(r, &b) = r.select(&b)
def anon(r, &) = r.map(&)
def both(r, &b) = [r.map(&b), r.select(&b)]
def left(r, &b)
  r.each(&b)
  :end
end
def found(r) = left(r) { |x, y| return [x, y] }

[Two.new, [[5, 6]].each_with_index, [1, 2], { a: 1 }, 1..2, Enumerator.new { |y| y.yield 1, 2; y << 3 }].each do |r|
  p mapped(r) { |x| break x }, found(r)
  p kept(r) { |x, y| y }, kept(r) { |x| x }
  p anon(r) { |x, y| y }, anon(r) { |*x| x }
  p both(r) { |x, y| next :n if y; x }
end

# a parameter with a default, and one behind a rest
def picked(r, &b) = r.filter_map(&b)
def flat(r, &b) = r.flat_map(&b)
def unique(r, &b) = r.uniq(&b)
[Two.new, [7, 8].each_with_index, [[5, 6]], 1..2].each do |r|
  p picked(r) { |x, y = 9| [x, y] }, flat(r) { |*x, y| [x, y] }
  p unique(r) { |x, y| y }, unique(r) { |*x| x }
end
