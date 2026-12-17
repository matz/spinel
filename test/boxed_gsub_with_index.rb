# gsub(pat).with_index { } and gsub! on a boxed receiver that holds a String:
# the substitution with the block values, the match variables set per match.
def number(str) = str.gsub(/\w/).with_index(1) { |m, i| "#{i}:#{m}" }
number(7) if ARGV.size > 99
p number("a b c")
def num0(str) = str.gsub(/\w/).with_index { |m, i| "#{i}#{$~[0].upcase}" }
num0(7) if ARGV.size > 99
p num0("xy z")
def bang(str)
  str.gsub!(/\d/).with_index { |m, i| (m.to_i + i).to_s }
  str
end
bang(1) if ARGV.size > 99
p bang(+"a1b2c3")
def stmt(str)
  acc = []
  str.gsub(/\w/).with_index(10) { |m, i| acc << [m, i]; m }
  acc
end
stmt(1) if ARGV.size > 99
p stmt("pq")
p((number(7) rescue $!.class))
