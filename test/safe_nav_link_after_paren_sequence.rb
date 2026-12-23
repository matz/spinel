# A `&.` call with a block whose receiver is a parenthesized sequence
# ending in another `&.` call waits for that inner guard, as it does
# with the bare link
n = 0
[nil, "ab"].each do |s|
  p (n += 1; s&.each_char)&.with_index { |ch, i| ch * i }
  p (n += 1; s&.each_char)&.map { |ch| ch * 2 }
  p (n += 1; s&.each_char)&.each_with_index&.to_a
end
p n
