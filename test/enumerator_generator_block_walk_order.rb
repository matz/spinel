# uniq, sort_by and zip with a block on a generator Enumerator take each
# value as the generator makes it, ahead of the next.
e = Enumerator.new do |y|
  puts "gen 1"; y << 1
  puts "gen 2"; y << 2
  puts "gen 3"; y << 3
end
r = e.each_with_index { |x, i| puts "ewi #{x} #{i}" }
p r.class
p e.zip([4, 5, 6]) { |a| puts "zip #{a}" }
p e.uniq { |x| puts "uniq #{x}"; x % 2 }
p e.sort_by { |x| puts "sb #{x}"; -x }
