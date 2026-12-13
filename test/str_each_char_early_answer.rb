# str.each_char followed by a method that can answer before the end (all?,
# any?, none?, one?, find, detect, find_index, include?, member?, first,
# take_while), and each_char.with_index(off) followed by one with a
# two-parameter block: the answers, over ASCII, multibyte UTF-8, binary and
# empty strings, with break and next in the block.

s = "abcdefg" * 300
u = "héllo wörld ✓ 日本語"
b = "\xff\x00ab\xe3\x81".b
e = ""

[s, u, b, e].each do |str|
  p str.each_char.all? { |c| c.bytesize == 1 }
  p str.each_char.any? { |c| c.bytesize > 1 }
  p str.each_char.none? { |c| c == "z" }
  p str.each_char.one? { |c| c == "w" }
  p str.each_char.find { |c| c > "f" }
  p str.each_char.detect { |c| c.ord > 200 }
  p str.each_char.find_index { |c| c == "l" }
  p str.each_char.find_index("o")
  p str.each_char.include?("ö")
  p str.each_char.member?("a")
  p str.each_char.first
  p str.each_char.first(3)
  p str.each_char.first(0)
  p str.each_char.take_while { |c| c < "e" }
  p str.each_char.all?(/[a-z]/)
  p str.each_char.any?("b")
  p str.each_char.none?(/\d/)
  p str.each_char.one?("h")
  p str.each_char.with_index.all? { |c, i| i < 5 || c != "x" }
  p str.each_char.with_index(1).any? { |c, i| i == 3 && c == "c" }
  p str.each_char.with_index.none? { |c, i| c == "日" && i > 2 }
  p str.each_char.with_index.one? { |c, i| i == 0 }
  p str.each_char.with_index(10).find { |c, i| i == 12 }
  p str.each_char.with_index.find_index { |c, i| c == "l" }
  p str.each_char.with_index.take_while { |c, i| i < 2 }
  p str.each_char.with_index.detect { _2 == 1 }
end

# the walk stops at the answer: the block runs up to it and no further
n = 0
p s.each_char.all? { |c| n += 1; c == "a" }
p n
n = 0
p u.each_char.with_index.any? { |c, i| n += 1; c == "l" }
p n

# break and next in the block
p s.each_char.find { |c| break 42 if c == "c" }
p s.each_char.any? { |c| next false if c == "a"; c == "b" }
p u.each_char.with_index.all? { |c, i| break [c, i] if i == 4; true }

# a one-parameter block over with_index takes the packed pair
p u.each_char.with_index.find { |x| x[1] == 1 }

# the receiver is evaluated once
calls = 0
mk = -> { calls += 1; "xyz" }
p mk.call.each_char.include?("y")
p calls

# a negative count
begin
  s.each_char.first(-1)
rescue ArgumentError => ex
  p ex.message
end
