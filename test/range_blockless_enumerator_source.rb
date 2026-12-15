# A Float or String Range's blockless map, select, min_by and the other
# walks answer an Enumerator that inspects as the Range, directly and
# through a method that forwards a block no site passes. A Float Range's
# raises TypeError when it is walked or asked its size, not when it is
# made; chunk_while and slice_when with no block raise ArgumentError.
def h(o, &b) = o.max_by(&b)
def k(o, &b) = o.map(&b)
def w(o, &b) = o.each_with_index(&b)
def v(o, &b) = o.each_with_index(&b)
r = 1.5..2.5
s = "a".."c"
%i[map select reject find find_index group_by partition min_by max_by minmax_by sort_by
   flat_map filter_map each_with_index each_entry reverse_each cycle each].each do |m|
  p r.public_send(m), s.public_send(m)
end
p r.map, s.select, r.each_with_index, s.min_by
p((r.chunk_while rescue $!.message), (r.slice_when rescue $!.message))
[r, [3, 1], s].each { |x| p((h(x) rescue $!.class)); p((k(x) rescue $!.class)) }
p w(r), v(s)
e = h(r)
p((e.next rescue $!.message), (e.size rescue $!.message), (e.to_a rescue $!.message))
p k("b".."d").to_a, h("b".."d").size, s.map.with_index.to_a
p r.find.size, r.map.with_index.class
p h([3, 1]) { |v| -v }, k("a".."b") { |t| t * 2 }
