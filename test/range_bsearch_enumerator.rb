# a blockless bsearch of a Range is an Enumerator, whose block's answers steer the search
e = (1..5).bsearch
p e, e.class, e.size
p e.each { |x| x >= 3 }, e.each { |x| false }
p e.next, e.next, e.next
begin
  e.next
rescue StopIteration => ex
  p ex.result
end
r = 1..100
p r.bsearch.each { |x| 50 <=> x }
p (0.0..10.0).bsearch.each { |x| x >= 2.5 }, (0.0...1.0).bsearch.each { |x| false }
p (1..2.5).bsearch.each { |x| x >= 1.75 }, (1..2.5).bsearch
p (1..).bsearch.each { |x| x >= 100 }, (..5).bsearch.each { |x| x >= -100 }
p (1..).bsearch.first(4), (0..2**20).bsearch.first(2)
p (1...1).bsearch.each { |x| true }
p (1..5).bsearch.with_index { |x, i| p [x, i]; x >= 2 }
[1..5, 1.0..2.0].each { |x| p x.bsearch, x.bsearch.each { |v| v >= 2 } }
def search(range, &block) = range.bsearch(&block)
def found(&block) = (1..9).bsearch(&block)
p search(1..9) { |x| x > 4 }, found { |x| x > 4 }, found.next
["a".."e", nil..nil].each do |x|
  x.bsearch
rescue TypeError => ex
  puts ex.message
end
begin
  (1..5).bsearch.each { |x| "a" }
rescue TypeError => ex
  puts ex.message
end
# with_index as a statement: the block's answers steer the search too
(1..100).bsearch.with_index { |x, i| p [x, i]; x >= 30 }
(1..).bsearch.with_index(1) { |x, i| p [x, i]; x >= 30 }
[1, 5, 9, 12].bsearch.with_index { |x, i| p [x, i]; x >= 9 }
p([1, 5, 9, 12].bsearch.with_index(1) { |x, i| p i; x >= 5 })
# each step reads the Array as the block left it
live = [1, 5, 9, 12]
p(live.bsearch.with_index { |x, i| live[1] = 7 if i == 0; p x; x >= 6 })
# the block's answers are checked as bsearch's own block's are
p([1, 5, 9, 12].bsearch.with_index { |x, i| Rational(5 - x, 1) })
begin
  [1, 5, 9, 12].bsearch.with_index { |x, i| "x" }
rescue TypeError => e
  puts e.message
end
holes = [1, nil, 9, 12]
p(holes.bsearch.with_index { |x, i| holes[1] = 7 if i == 0; x >= 6 })

# one that a method answers
def probes = (1..5).bsearch
def list_probes = [1, 2, 3, 4, 5].bsearch
probes.with_index { |x, i| p [x, i]; x >= 2 }
probes.with_index(1) { |x, i| p [x, i]; x >= 2 }
probes.each_with_index { |x, i| p [x, i]; x >= 2 }
list_probes.with_index { |x, i| p [x, i]; x >= 2 }
