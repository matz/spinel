# frozen_string_literal: true
# Edge cases for Regexp wrapper optimizations (rindex/rpartition/byterindex,
# start_with?, match?, scan with in-place mutation, NUL-safe slice!/[]=,
# Regexp.escape LUT, MatchData#hash/#==, duplicate named captures, frame push/pop).

# --- 1. rindex / rindex(re, pos) / byterindex / rpartition ---
puts "=== rindex/rpartition ==="
p "aaa".rindex(/a+/)
p "aaa".rindex(/aa/, 2)
p "aaa".rindex(/a/, 0)
p "aaa".rindex(/a/, -1)
p "aaa".rindex(/a/, -3)
p "aaa".rindex(/a/, -4)
p "aaa".rindex(/a/, 100)
p "abc".rindex(/z/)
p "abc".rindex(//)
p "abc".rindex(//, 1)
p "abc".rindex(/$/)
p "".rindex(//)
p "".rindex(/a/)

# \K and \G
p "foobar".rindex(/foo\Kbar/)
p "foobar".rindex(/foo\Kbar/, 2)
p "foobar".rindex(/foo\Kbar/, 0)
p "foobar".rpartition(/foo\Kbar/)
p "abc".rindex(/\G/)
p "abc".rindex(/\G/, 1)
p "abc".rindex(/\Gb/, 1)
p "abc".rindex(/\Ga/, 1)
p "abc".rpartition(/\G/)

# UTF-8 and binary
p "café café".rindex(/é/)
p "café café".rindex(/é/, 4)
p "café café".rindex(/é/, 2)
p "café café".rpartition(/é/)
p "😀a😀b".rindex(/😀/, 1)
p "😀a😀b".rindex(/a/, 2)
p "\xFFa\xFFb".b.rindex(/a/)
p "\xFFa\xFFb".b.rpartition(/a/)
p "".rpartition(/a/)
p "abc".rpartition(//)
p "abc".rpartition(/z/)

# $~ after rindex / rpartition
"xyz" =~ /(y)/
p "abc".rindex(/(b)/)
p $~&.to_a
p "abc".rindex(/z/)
p $~
"xyz" =~ /(y)/
p "abc".rindex(/a/, -10)
p $~
p "ab12cd34".rpartition(/(\d+)/)
p $~&.to_a
p "abcdef".rpartition(/(\d+)/)
p $~

# $~ after index(re, pos)
"xyz" =~ /(y)/
p "a1b2".index(/(\d)/, 2)
p $~&.to_a
p "a1b".index(/\d/, 2)
p $~
"xyz" =~ /(y)/
p "a1b".index(/\d/, 9)
p $~
"xyz" =~ /(y)/
p "é1b2".index(/(\d)/, 2)
p $~&.pre_match

# --- 2. start_with? ---
puts "=== start_with? ==="
"xyz" =~ /(y)/
p "abc".start_with?(/abc/)
p $~&.to_a
p "xabc".start_with?(/abc/)
p $~
"xyz" =~ /(y)/
p "123abc".start_with?(/(\d+)/)
p $~&.to_a
p "abc123".start_with?(/(\d+)/)
p $~
"xyz" =~ /(y)/
p "foobar".start_with?(/foo\K(bar)/)
p [$&, $1]
p "xfoobar".start_with?(/foo\K(bar)/)
p $~
p "".start_with?(//)
p "".start_with?(/a/)
p "".start_with?(/[0-9]+/)
p "".start_with?(/[0-9]*/)
p "abc".start_with?(/\A/)
p "abc".start_with?(/\Ga/)
p "xabc".start_with?(/\Ga/)

# --- 3. match? with captures (does not clobber $~) ---
puts "=== match? ==="
"hello" =~ /(ell)/
p "aaabaaa".match?(/(a+)(b)(a+)/)
p "aaabaaa".match?(/(a+)\1/)
p "foobar".match?(/foo\Kbar/)
p "café".match?(/é/, 2)
p "café".match?(/é/, 4)
p "café".match?(/é/, -1)
p "café".match?(/é/, -10)
p "café".match?(/é/, 10)
p [$&, $1] # unchanged from "hello" =~ /(ell)/

# --- 4. scan { } with $~, in-place mutation, nested match, frame push/pop ---
puts "=== scan ==="
s = +"abacada"
seen = []
s.scan(/(a)/) { seen << [$&, $1, $~.begin(0), $~.string] }
p seen

# In-place mutation via []= and upcase!
sm = +"a1a2a3"
saved_mds = []
sm.scan(/([a-zA-Z])(\d)/) do |a, b|
  saved_mds << [$&, $1, $2, $~.string]
  if b == "1"
    sm.upcase!
  elsif b == "2"
    sm[4] = "z"
  end
end
p saved_mds
p sm

# In-place setbyte mutation (direct and via helper method -> sp_str_setbyte_cow)
sb = +"a1a2a3"
sb_res = []
sb.scan(/(.)(\d)/) do |_, d|
  sb_res << [$&, $1, $~.string]
  sb.setbyte(2, 88) if d == "1" # 'X'
end
p sb_res

def flip_byte(x)
  x.setbyte(2, 88) # 'X'
end

sb2 = +"a1a2a3"
sb2_res = []
sb2.scan(/(.)(\d)/) do |_, d|
  sb2_res << [$&, $1, $~.string]
  flip_byte(sb2) if d == "1"
end
p sb2_res

# Nested match inside scan block
sn = +"a1b2c3"
sn_res = []
sn.scan(/([a-z])(\d)/) do
  sn_res << [$1, $2, $~.string]
  "zzz" =~ /(z)/
end
p sn_res

# Helper method with its own match called inside scan block
def helper_match(x)
  x =~ /(q+)/
  $1
end

sh = +"a1a2a3"
sh_res = []
sh.scan(/(a)(\d)/) do
  h = helper_match("qqq")
  sh_res << [$1, $2, h, $~.string]
end
p sh_res

# Length change inside scan raises RuntimeError
sl = +"a1a2"
begin
  sl.scan(/a/) { sl << "x" }
  puts "NO_RAISE"
rescue RuntimeError => e
  p e.message
end

# --- 5. slice! and []= with embedded NULs ---
puts "=== NUL-safe slice!/[]= ==="
sn1 = +"a\0b\0c"
p sn1.slice!(/b/)
p [sn1.bytesize, sn1.bytes]

sn2 = +"a\0b\0c"
sn2[/b/] = "X\0Y"
p [sn2.bytesize, sn2.bytes]

sn3 = +"a\0b"
p sn3.slice!(/\0/)
p [sn3.bytesize, sn3.bytes]

# --- 6. Regexp.escape ---
puts "=== Regexp.escape ==="
p Regexp.escape("\t\n\v\f\r \#$()*+-.?[\\]^{|}")
plain = "abcdef012345"
ep = Regexp.escape(plain)
p [ep == plain, ep.equal?(plain), ep.frozen?]
nul_esc = Regexp.escape("a\0b.c*d")
p [nul_esc.bytesize, nul_esc.bytes]

# --- 7. MatchData#hash / #== / to_a / captures / duplicate named captures ---
puts "=== MatchData ==="
m1 = "a\0x".match(/a/)
m2 = "a\0y".match(/a/)
m3 = "a\0x".match(/a/)
p [m1 == m2, m1.eql?(m2), m1 == m3, m1.eql?(m3), m1.hash == m3.hash, m1.hash == m1.hash]

m4 = "foo123bar".match(/(foo)(\d+)?(bar)/)
p m4.to_a
p m4.captures
m5 = "foobar".match(/(foo)(\d+)?(bar)/)
p m5.to_a
p m5.captures

re_dup = /(?<x>a)|(?<x>b)/
p re_dup.match("a")[:x]
p re_dup.match("b")[:x]
re_dup_opt = /(?<x>a)?(?<x>b)?/
p re_dup_opt.match("")[:x]
p re_dup_opt.match("a")[:x]
p re_dup_opt.match("b")[:x]
p re_dup_opt.match("ab")[:x]

# --- 8. Frame push/pop isolation ---
puts "=== frame isolation ==="
def callee_hit
  "hello world" =~ /(world)/
  $1
end

def callee_miss
  "hello" =~ /(zzz)/
  $~
end

"nope" =~ /zzz/
p $~
p callee_hit
p $~

"prefix-ABC-suffix" =~ /(A)(B)(C)/
p [$&, $1, $2, $3, $`, $']
p callee_hit
p [$&, $1, $2, $3, $`, $']
p callee_miss
p [$&, $1, $2, $3, $`, $']
