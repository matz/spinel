# spinel: gc-stress
# Edge cases for Regexp.union, String#byterindex, and Regexp-based gsub/sub.

def md(m)
  m.nil? ? nil : [m[0], m[1], m[2], m.pre_match, m.post_match, m.byteoffset(0)]
end

def rescue_cls
  yield
rescue => e
  e.class.name
end

# ---- 1. Regexp.union (via runtime array -> sp_re_union_array) ----
a_empty = []
p Regexp.union(a_empty).source
p Regexp.union(a_empty).match?("")
a_blank = [""]
p Regexp.union(a_blank).source
p Regexp.union(a_blank).match?("")
a_blanks = ["", "a", ""]
p Regexp.union(a_blanks).source
r_one = /foo/i
a_one = [r_one]
p Regexp.union(a_one).source, Regexp.union(a_one).options == r_one.options

many = (0...120).map { |i| i % 6 == 0 ? Regexp.new("rx_#{i}", i % 12 == 0 ? Regexp::IGNORECASE : 0) : "lit.#{i}*" }
u = Regexp.union(many)
p u.match?("lit.0*"), u.match?("lit.1*"), u.match?("litX1*"), u.match?("RX_0"), u.match?("RX_6"), u.match?("rx_6"), u.match?("lit.119*")

# Escaping of control characters and metacharacters
a_esc = ["a.b", "c\nd\te\rf", /g.h/m, /i/x]
u_esc = Regexp.union(a_esc)
p u_esc.source
p u_esc.match?("a.b"), u_esc.match?("axb"), u_esc.match?("c\nd\te\rf"), u_esc.match?("g\nh")

# Embedded NULs in Regexp.union
a_nul = ["a\0b", "c\0d"]
u_nul = Regexp.union(a_nul)
p u_nul.match?("a\0b"), u_nul.match?("aXb"), u_nul.match?("c\0d")

# Binary String element in Regexp.union
a_bin = ["\xff".b, "ab"]
u_bin = Regexp.union(a_bin)
p u_bin.encoding.name, u_bin.match?("\xff".b), u_bin.match?("ab".b)

# Invalid elements raise TypeError (both first and after valid elements)
a_bad1 = [123, "x"][0, 1]
a_bad2 = ["ok", /re/, 456]
p rescue_cls { Regexp.union(a_bad1) }
p rescue_cls { Regexp.union(a_bad2) }

# ---- 2. String#byterindex ----
# Exact match at start, earlier match, overlapping matches, start == bytesize, clamping
/(stale)/ =~ "stale"
p "abcabc".byterindex(/b/, 4), md($~)
p "abcabc".byterindex(/b/, 3), md($~)
p "abcabc".byterindex(/b/, 1), md($~)
p "abcabc".byterindex(/b/, 0), md($~)

/(stale)/ =~ "stale"
p "aaa".byterindex(/aa/, 2), md($~)
p "aaa".byterindex(/aa/, 1), md($~)
p "aaaa".byterindex(/(a+)/, 4), md($~)
p "aaaa".byterindex(/(a+)/, 2), md($~)

# Zero-width matches and empty string
p "abc".byterindex(//, 3), md($~)
p "abc".byterindex(//, 1), md($~)
p "abc".byterindex(/^/, 2), md($~)
p "abc".byterindex(/$/, 3), md($~)
p "abc".byterindex(/$/, 2), md($~)
p "abc".byterindex(/a*/, 3), md($~)
p "".byterindex(//), md($~)
p "".byterindex(/a/), md($~)

# \K (keep)
p "abab".byterindex(/a\Kb/), md($~)
p "abab".byterindex(/a\Kb/, 2), md($~)
p "abab".byterindex(/a\Kb/, 1), md($~)
p "abc".byterindex(/a\Kb/, 0), md($~)

# Negative offsets and clamping past end
p "abcabc".byterindex(/b/, -1), md($~)
p "abcabc".byterindex(/b/, -2), md($~)
p "abcabc".byterindex(/b/, -5), md($~)
/(stale)/ =~ "stale"
p "abcabc".byterindex(/b/, -7), md($~)
p "abcabc".byterindex(/b/, 100), md($~)

# Miss clears $~
/(stale)/ =~ "stale"
p ("a" * 200).byterindex(/z/), md($~)

# UTF-8 multibyte and BINARY
utf = "aéb€c"
p utf.byterindex(/é/), md($~)
p utf.byterindex(/é/, 3), md($~)
p utf.byterindex(/é/, 1), md($~)
p utf.byterindex(/a/, 0), md($~)
p "é".byterindex(/(?=.)/, 2), md($~)
p "a😀b😀".byterindex(/a|😀/, 5), md($~)
p "ababa".byterindex(/(?<=a)b/, 2), md($~)
p "ababa".byterindex(/(?<=a)b/, 4), md($~)
bin = "héllo".b
p bin.byterindex(/\xA9/n), md($~)
p bin.byterindex(/\xC3/n, 2), md($~)
p bin.byterindex(/\xC3/n, 1), md($~)

# Long greedy runs, trailing misses, split greedy, and early-only hits
long_a = "a" * 10000
p long_a.byterindex(/(a+)/), $~[1], $~.byteoffset(0)
p (long_a + "b").byterindex(/a+/), $~[0], $~.byteoffset(0)
p ("a" * 5000 + "x" * 5000).byterindex(/(a+)/), $~[1], $~.byteoffset(0)
p ("a" + "x" * 10000).byterindex(/a/), $~[0], $~.byteoffset(0)
/(stale)/ =~ "stale"
p ("x" * 10000).byterindex(/y/), md($~)

# \G semantics and long greedy \G alternation in byterindex
/(stale)/ =~ "stale"
p "abc".byterindex(/\Ga/), md($~)
p "abc".byterindex(/\Gb/, 1), md($~)
/(stale)/ =~ "stale"
p "abc".byterindex(/\Gb/, 2), md($~)
p "abc".byterindex(/\Gc/, 2), md($~)
p "abc".byterindex(/a.\Gc/, 2), md($~)
p "abc".byterindex(/a\Gb/, 1), md($~)
p "abc".byterindex(/abc\G/), md($~)
p "ab".byterindex(/\G/), md($~)
p "abc".byterindex(/\G[bc]|a/, 2), md($~)
p "abc".byterindex(/\G[bc]|a/, 1), md($~)
p "abc".byterindex(/\G[bc]|a/), md($~)
p (long_a + "b").byterindex(/\Gz|a+/), $~[0], $~.byteoffset(0)
p (long_a + "b").byterindex(/\Gz|a+/, 5000), $~[0], $~.byteoffset(0)

# Backtracking-heavy prefix must not mask a clean match to its right
p ("a" * 40 + "b" + "c" * 100).byterindex(/(?:(a+)+\1z|b)/), md($~)

# ---- 3. String#gsub and String#sub ----
# Zero matches: fresh copy, preserves encoding, clears $~, bang returns nil
/(stale)/ =~ "stale"
s0 = "hello"
g0 = s0.gsub(/z/, "X")
p g0, g0.encoding.name, g0.equal?(s0), md($~)
/(stale)/ =~ "stale"
s0b = "h\xff".b
g0b = s0b.gsub(/z/, "X")
p g0b.bytes, g0b.encoding.name, g0b.equal?(s0b), md($~)
t0 = +"hello"
p t0.gsub!(/z/, "X"), t0
t1 = +"hello"
p t1.sub!(/z/, "X"), t1

# Literal replacement without backslash (empty, short, long, many matches)
p "ab" * 4 + "c", ("ab" * 4 + "c").gsub(/a/, ""), ("ab" * 4 + "c").gsub(/a/, "XYZ")
p ("ab" * 80).gsub(/a/, "WXYZ").bytesize
p "abcabc".sub(/b/, "BBB"), md($~)
p "abcabc".sub(/b/, ""), md($~)
/(stale)/ =~ "stale"
p "a1b2c3".gsub(/(\d)/, "X"), md($~)

# Backslash escapes: \&, \0, \1..\9, \`, \', \+, \\, \k<name>, unrecognized, trailing \
p "a1b2".gsub(/([a-z])(\d)/, '<\&|\0|\2-\1|\+|\\\\>'), md($~)
p "a1b2".sub(/([a-z])(\d)/, '<\&|\0|\2-\1|\+|\\\\>'), md($~)
p "foo-bar-baz".gsub(/bar/, '[\`|\\\']')
p "foo-bar-baz".sub(/bar/, '[\`|\\\']')
p "x1y2z3".gsub(/\d/, '(\`:\\\')')
p "a1 b".gsub(/(a)(\d)?/, '[\+]')
p "ab cd".gsub(/(?<w>[a-z]+)/, '{\k<w>}')
p "ab cd".sub(/(?<w>[a-z]+)/, '{\k<w>}')
p "ab".gsub(/a/, '\x\k\'name\'\\\\')
p "ab".sub(/a/, '\x\k\'name\'\\\\')
p "ab".gsub(/a/, 'end\\')
p "ab".sub(/a/, 'end\\')

# Unknown named backreference raises IndexError cleanly
p rescue_cls { "ab".gsub(/(?<x>a)/, '\k<missing>') }
p rescue_cls { "ab".sub(/(?<x>a)/, '\k<missing>') }

# Zero-width matches in gsub and sub
p "abc".gsub(/^/, ">")
p "abc".gsub(/$/, "<")
p "abc".gsub(//, "-")
p "a-b".gsub(/\b/, "|")
p "".gsub(//, "x")
p "abc".sub(/^/, ">")
p "abc".sub(//, "-")

# Embedded NULs in subject and replacement (including \' and \`)
snul = "a\0b\0c"
p snul.gsub(/b/, "X").bytes
p snul.gsub(/b/, "Y\0Z").bytes
p snul.gsub(/a/, "\\'").bytes
p snul.gsub(/c/, "\\`").bytes
p snul.sub(/a/, "\\'").bytes
p snul.sub(/b/, "Y\0Z").bytes
