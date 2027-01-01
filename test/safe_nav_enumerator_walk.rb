# a call with &. on an Enumerator reads it once, from the block's own walk

require "tmpdir"
path = File.join(Dir.tmpdir, "spinel_safe_nav_enumerator_walk_#{$$}.txt")
File.write(path, "a\nb\nc\n")
File.open(path) { |f| e = f.each_line; e&.each { |l| p l } }
File.open(path) { |f| e = f.each_line; e&.each_with_index { |l, i| p [l, i, f.lineno] } }
File.open(path) { |f| e = f.each_line; q = e&.each_with_index { |l, i| break i if l == "b\n" }; p q, f.pos }
File.open(path) { |f| e = f.each_line; q = e&.each_slice(2) { |l| break l }; p q }
File.open(path) { |f| e = f.each_line; q = e&.each_entry { |l| break l }; p q }
File.open(path) { |f| e = f.each_char; q = e&.each_cons(2) { |a| break a }; p q }
File.delete(path)

q = [1, 2].cycle&.each_with_index { |x, i| break [x, i] if i == 4 }
p q
c = [1, 2].cycle
p(c&.each_slice(3) { |a| break a })

g = Enumerator.new { |y| puts "run"; y << 1; y << 2; :end }
g&.each { |x| p x }
p(g&.each { |x| p x })
g&.each_with_index { |x, i| p [x, i] }
p(g&.each_slice(1) { |x| p x }.equal?(g))
g&.each_cons(2) { |x| p x }
p g&.map { |x| x + 1 }

def walk(e) = e&.each_with_index { |x, i| break x + i if i == 1 }
p walk([5, 6].each), walk(nil)
