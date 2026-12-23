# Typed String and Integer fast paths for sort_by / sort_by! and poly Array#sort / sort!

# Equal keys keep original order (stability), prefixes, empty strings, embedded NUL, high bytes
rows = [
  [1, "b"], [2, "a"], [3, ""], [4, "a\0b"], [5, "a\0a"],
  [6, "a"], [7, "aa"], [8, "\xC3\xA9"], [9, "\xC3\xA0"], [10, "ab"],
]
p rows.sort_by { |r| r[1] }.map { |r| r[0] }

# sort_by! mutates in place and returns self
m = [[3, "cc"], [1, "a"], [2, "b"], [4, "a"]]
ret = m.sort_by! { |r| r[1] }
p ret.equal?(m), m.map { |r| r[0] }

# Poly Array of Strings (sort and sort!)
poly_s = rows.map { |r| r[1] }
p poly_s.sort
poly_s2 = poly_s.dup
p poly_s2.sort!.equal?(poly_s2), poly_s2 == poly_s.sort

# Mixed encodings (ASCII-8BIT vs UTF-8 with identical non-ASCII bytes: BINARY < UTF-8)
u = "\xC3\xA9"
b = "\xC3\xA9".b
enc_rows = [[1, u], [2, b], [3, "abc"], [4, "abc".b]]
p enc_rows.sort_by { |r| r[1] }.map { |r| [r[0], r[1].encoding.name] }
enc_arr = [u, b, "z", "a".b]
p enc_arr.sort.map { |s| [s.bytes, s.encoding.name] }

# Integer keys (sort_by, sort_by!, poly sort)
int_rows = [[1, 30], [2, -5], [3, 10], [4, -5], [5, 0]]
p int_rows.sort_by { |r| r[1] }.map { |r| r[0] }
poly_i = int_rows.map { |r| r[1] }
p poly_i.sort

# Larger than the 256-element stack buffer (exercises malloc path)
big_s = (0...300).map { |i| [i, "key_#{(i * 73) % 300}_#{i % 7}"] }
p big_s.sort_by { |r| r[1] }.first(5)
p big_s.sort_by { |r| r[1] }.last(5)
big_i = (0...300).map { |i| [i, (i * 97) % 300] }
p big_i.sort_by { |r| r[1] }.first(5)
p big_i.map { |r| r[1] }.sort.first(5)

# Mixed kinds and nil key still raise ArgumentError
[
  -> { [[1, "a"], [2, 1]].sort_by { |r| r[1] } },
  -> { [[1, "a"], [2, nil]].sort_by { |r| r[1] } },
  -> { [[1, 1], [2, nil]].sort_by { |r| r[1] } },
  -> { ["a", 1].sort },
  -> { [1, nil].sort },
].each do |fn|
  begin
    fn.call
    p :no_error
  rescue ArgumentError => e
    p e.class
  end
end

# Array mutated by the key block while keys are computed
mut = [[1, "c"], [2, "a"], [3, "b"]]
res = mut.sort_by do |r|
  mut[2] = [30, "b"] if r[0] == 1
  r[1]
end
p res.map { |r| r[0] }

# String subclass with custom <=> must bypass the plain String fast path
class RevStr < String
  def <=>(other)
    other.to_s <=> to_s
  end
end
subs = [RevStr.new("a"), RevStr.new("c"), RevStr.new("b")]
p subs.sort.map(&:to_s)
p subs.sort_by { |s| s }.map(&:to_s)
