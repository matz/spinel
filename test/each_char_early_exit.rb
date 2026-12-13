s = "abcdef"
p s.each_char.all? { |c| c < "g" }
p s.each_char.all? { |c| c < "d" }
p s.each_char.any? { |c| c == "c" }
p s.each_char.any? { |c| c == "z" }
p s.each_char.none? { |c| c == "z" }
p s.each_char.none? { |c| c == "c" }
p s.each_char.one? { |c| c == "c" }
p s.each_char.one? { |c| c >= "a" }
p s.each_char.one? { |c| c == "z" }
p s.each_char.find { |c| c > "b" }
p s.each_char.find { |c| c == "z" }
p s.each_char.detect { |c| c > "d" }
p s.each_char.find(-> { :miss }) { |c| c == "z" }
p s.each_char.find(-> { :miss }) { |c| c == "c" }
p s.each_char.detect(-> { :none }) { |c| c == "z" }

empty = ""
p empty.each_char.all? { |c| false }
p empty.each_char.any? { |c| true }
p empty.each_char.none? { |c| true }
p empty.each_char.one? { |c| true }
p empty.each_char.find { |c| true }
p empty.each_char.find(-> { :empty }) { |c| true }

mb = "あいうえお"
p mb.each_char.all? { |c| c != "お" }
p mb.each_char.find { |c| c == "う" }
p mb.each_char.with_index(1).find { |c, i| i == 3 }
p mb.each_char.with_index(1).find(-> { :no }) { |c, i| i == 9 }

p s.each_char.with_index.all? { |c, i| i < 6 }
p s.each_char.with_index.all? { |c, i| i < 2 }
p s.each_char.with_index.any? { |c, i| c == "d" && i == 3 }
p s.each_char.with_index.none? { |c, i| i == 9 }
p s.each_char.with_index.one? { |c, i| c == "b" && i == 1 }
p s.each_char.with_index.find { |c, i| i == 4 }
p s.each_char.with_index.detect(-> { :nope }) { |c, i| i == 9 }
p s.each_char.with_index(10).all? { |c, i| i >= 10 }
p s.each_char.with_index(10).find { |c, i| i == 12 }
p s.each_char.with_index.all? { |c| c.size == 1 }

p s.each_char.all? { |c| break :brk if c == "b"; true }
p s.each_char.find { |c| break :fbrk if c == "b"; false }
p s.each_char.with_index.all? { |c, i| break [c, i] if i == 2; true }
p s.each_char.all? { |c| next false if c == "c"; true }
p s.each_char.any? { |c| next true if c == "c"; false }

def early_ret(str)
  str.each_char.all? { |c| return :ret if c == "b"; true }
end
p early_ret("abc")

calls = 0
big = "abcdefg" * 500
big.each_char.all? { |c| calls += 1; false }
p calls
calls = 0
big.each_char.one? { |c| calls += 1; true }
p calls
calls = 0
big.each_char.with_index.find { |c, i| calls += 1; i == 2 }
p calls

mut = +"abc"
seen = []
mut.each_char.all? { |c| seen << c; mut.clear; true }
p seen
