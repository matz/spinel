# a blockless find_index on a boxed Struct, Set, Enumerator or Array is an
# Enumerator over the items; find_index(v) is the value form
Pt = Struct.new(:a, :b)
rows = [Pt.new(1, 2), Set.new([3, 4]), [5, 6].each, [7, 8]]
rows.each do |r|
  e = r.find_index
  p e.class
  p e.to_a
  p e.size
  p e.each { |x| x == 4 || x == 6 || x == 8 }
  p e.with_index.to_a
  p r.find_index(2)
end
rows.each do |r|
  e = r.find_index
  puts e.inspect.sub(/0x\h+/, "XX")
  puts e.to_s.sub(/0x\h+/, "XX")
  p e.next
  p r.select.inspect
  p r.sort_by.inspect
end
