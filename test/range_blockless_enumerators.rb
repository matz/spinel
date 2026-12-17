r = ((1..5).cycle(2).to_a rescue $!.class)
p r

r = ((1..5).each_entry.to_a rescue $!.class); p r        # Ruby: [1, 2, 3, 4, 5]      Spinel: NoMethodError
r = ((1..).each_slice(2).first(2) rescue $!.class); p r  # Ruby: [[1, 2], [3, 4]]     Spinel: RangeError

r = ((1..).each_cons(2).first(2) rescue $!.class); p r        # Ruby: [[1, 2], [2, 3]]   Spinel: RangeError
r = ((1..).each_with_index.first(2) rescue $!.class); p r     # Ruby: [[1, 0], [2, 1]]   Spinel: NoMethodError

p((1..3).each_with_index.to_a)   # => [[1, 0], [2, 1], [3, 2]]

o = []; (1..3).cycle(2) { |x| o << x }; p o    # => [1, 2, 3, 1, 2, 3]
o = []; (1..3).each_entry { |x| o << x }; p o   # => [1, 2, 3]

r = ((1..).each_slice(3).first(1) rescue $!.class); p r
r = ((5..).each_with_index.first(3) rescue $!.class); p r
r = ((1..).lazy.with_index(10).first(2) rescue $!.class); p r
r = ([1, 2, 3, 4].each_cons(2).to_a rescue $!.class); p r

# an endless or beginless Range's blockless map, select, reject, sort_by and
# each_entry walk it as they are read; a beginless one raises only then
p (1..).map.first(2), (1..).map.size, (1..).map.with_index.first(2)
p (1..).select.first(2), (1..).reject.first(2), (1..).each_entry.first(2)
r = (1..)
p r.select.first(2), r.sort_by.size, r.each.size
e = (..5).each
p :made
p((e.size rescue $!.message), (e.first(1) rescue $!.message))
p(((..5).map.next rescue $!.message), ((..5).select.first(1) rescue $!.message))
p(((..5).each.with_index.size rescue $!.message), ((..5).each_slice(2).size rescue $!.message))
p(((..5).each_slice(2).each_cons(2).size rescue $!.message), ((..nil).map.first(1) rescue $!.message))
e = (..5).each_with_index
p e, (e.first(1) rescue $!.message), (1..).each_with_index
p (1..3).select, (1..3).find_all
