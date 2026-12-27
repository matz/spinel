# the block of inject(&:+) of a reopened Enumerable, kept in a variable or
# handed on to map
module Enumerable
  def inject(*a, &b)
    k = b
    k.call(3, 4)
  end
  def reduce(*a, &) = map(&)
end

rv = []
p rv.inject(&:+)
p [5].inject(&:-)
p [3, 1].each_with_index.reduce(&:+)
p [3, 1].each_with_index.each.reduce(&:-)
begin
  [3, 1].reduce(&:+)
rescue ArgumentError => e
  puts e.message
end
