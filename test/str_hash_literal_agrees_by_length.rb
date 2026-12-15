# A literal's hash is baked in by the compiler and a built String's is
# computed at run time, eight bytes at a time with a tail read from the ends:
# keys of every tail length, with a NUL and with non-ASCII bytes, find each
# other both ways.
lits = ["", "a", "ab", "abc", "abcd", "abcde", "abcdefg", "abcdefgh",
        "abcdefghi", "abcdefghijklmno", "abcdefghijklmnop", "abcdefghijklmnopq",
        "abcdefghijklmnopqrstuvwxyz0123456", "a\0b", "abcdefgh\0", "é", "日本語の文字列"]
built = lits.map { |s| s.bytes.map(&:chr).join.force_encoding("UTF-8") }
h = {}
lits.each_with_index { |s, i| h[s] = i }
puts built.map { |s| h[s] }.inspect
g = {}
built.each_with_index { |s, i| g[s] = i }
puts lits.map { |s| g[s] }.inspect
puts lits.zip(built).all? { |a, b| a.hash == b.hash && a.eql?(b) }
puts ("abcd" "efghi").hash == built[8].hash
puts "abcdefgh".hash == "abcdefgi".hash
puts "a".b.hash == "a".hash
puts "é".b.hash == "é".hash
