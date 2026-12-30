# Rewinding the Enumerator of a call on an Enumerator rewinds that one, too; walking it does not.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue StopIteration => e
  puts "#{n}: #{e.class}"
end
s = [3, 1, 2].each
g = Enumerator.new { |y| y << 3; y << 1; y << 2 }
t("min_by n") { s.next; s.min_by(2).rewind; s.next }
t("max_by n") { s.max_by(2).rewind; s.next }
t("each_slice") { s.next; s.each_slice(2).rewind; s.next }
t("each_cons") { s.next; s.each_cons(2).rewind; s.next }
t("map") { s.next; s.map.rewind; s.next }
t("select") { s.next; s.select.rewind; s.next }
t("min_by") { s.next; s.min_by.rewind; s.next }
t("with_index") { s.rewind; s.next; s.with_index.rewind; s.next }
t("each_with_index") { s.rewind; s.next; s.each_with_index.rewind; s.next }
t("nested") { s.rewind; s.next; s.map.with_index.rewind; s.next }
t("cycle") { s.rewind; s.next; s.cycle.rewind; s.next }
t("g min_by n") { g.next; g.min_by(2).rewind; g.next }
t("g each_slice") { g.next; g.each_slice(2).rewind; g.next }
t("g map") { g.rewind; g.next; g.map.rewind; g.next }
t("walk") { s.rewind; s.next; s.min_by(2) { |x| x }; s.next }
t("walk2") { s.rewind; s.next; e = s.min_by(2); e.next; e.size; s.next }
