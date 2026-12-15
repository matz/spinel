# s.each_char handed on to each_with_index, with_index, each_slice or
# each_cons, then to an answer that may come early: the answers, the
# indexes and the block's binding of the element are CRuby's.
s = "héllo wörld"
p s.each_char.each_with_index.find { |c, i| i == 3 }
p s.each_char.each_with_index.find { |x| x[1] == 2 }
p s.each_char.each_with_index.detect { |(c, i)| c == "o" }
p s.each_char.each_with_index.find { |c, i| c == "z" }
p s.each_char.each_with_index.any? { |c, i| c == "w" && i == 6 }
p s.each_char.each_with_index.any?(["l", 3])
p s.each_char.each_with_index.all? { |c, i| i < 20 }
p s.each_char.each_with_index.all?(Array)
p s.each_char.each_with_index.none? { |c, i| c == "z" }
p s.each_char.each_with_index.none?(["z", 0])
p s.each_char.each_with_index.one? { |c, i| c == "w" }
p s.each_char.each_with_index.one? { |c, i| c == "l" }
p s.each_char.each_with_index.one?(["h", 0])
p s.each_char.each_with_index.first
p s.each_char.each_with_index.first(3)
p s.each_char.each_with_index.first(0)
p s.each_char.each_with_index.take(2)
p s.each_char.each_with_index.take(100).size
p s.each_char.each_with_index.take_while { |c, i| c != " " }
p s.each_char.each_with_index.find_index { |c, i| c == "l" }
p s.each_char.each_with_index.find_index(["o", 4])
p s.each_char.each_with_index.find_index(["o", 5])
p s.each_char.each_with_index.include?(["l", 2])
p s.each_char.each_with_index.member?(["l", 9])
p s.each_char.with_index.any? { |x| x[0] == "o" }
p s.each_char.with_index(1).first(2)
p s.each_char.with_index(nil).first
p s.each_char.with_index(10).find { |c, i| c == "w" }
p s.each_char.with_index(5).find { |x| x[1] == 7 }
off = 3
p s.each_char.with_index(off).find_index { |c, i| i == 5 }
p s.each_char.each_slice(2).first
p s.each_char.each_slice(3).first(2)
p s.each_char.each_slice(2).find { |a| a[0] == "o" }
p s.each_char.each_slice(2).any? { |a, b| b == "l" }
p s.each_char.each_slice(4).take_while { |a| !a.include?("r") }
p s.each_char.each_slice(4).include?(["r", "l", "d"])
p s.each_char.each_slice(5).find { |a| a.size < 5 }
p s.each_char.each_cons(2).find { |a, b| a == b }
p s.each_char.each_cons(3).first
p s.each_char.each_cons(3).take(2)
p s.each_char.each_cons(20).first
p s.each_char.each_cons(2).find_index { |a, b| b == "o" }
p "".each_char.each_with_index.first
p "".each_char.each_slice(2).first
p "".each_char.each_slice(2).first(2)
[-> { s.each_char.each_slice(0).first }, -> { s.each_char.each_cons(-1).find { |a| true } },
 -> { s.each_char.each_with_index.first(-1) }, -> { s.each_char.each_slice(2).take(-2) }].each do |f|
  f.call
rescue ArgumentError => e
  p e.message
end

# the string changed by the walk
t = +"abcdef"
p t.each_char.each_with_index.find { |c, i| t << "x" if i == 0; i == 7 }
u = +"abc"
p u.each_char.with_index { |c, i| u << "x" if i == 0; break [c, i] if i > 4 }
p s.each_char.with_index(1) { |c, i| break i if c == "r" }

# chains that ask the Enumerator itself, or a block form: each_char's own
p s.each_char.each_slice(2).size
p s.each_char.with_index.size
p s.each_char.each_slice(4).to_a.last
p s.each_char.with_index.each_slice(2).first
p s.each_char.each_slice(2).each_with_index.find { |a, i| i == 1 }
p s.each_char.with_object([]).first
