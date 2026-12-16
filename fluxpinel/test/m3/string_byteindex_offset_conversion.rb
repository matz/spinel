# The offset of index, rindex, byteindex and byterindex converts by to_int
# (to_str is the pattern's alone), and an offset past the word raises
# RangeError

# The big Integers are literals: a build where an Integer overflow raises
# has no 2**100 to compute.
wide = 1267650600228229401496703205376
[[:byteindex, wide], [:byterindex, wide], [:byteindex, -wide], [:index, wide]].each do |m, o|
  begin
    p "abc".send(m, /b/, o)
  rescue RangeError => e
    p [m, e.class, e.message]
  end
end

big = Object.new
def big.to_int = 1267650600228229401496703205376
begin
  "abc".byteindex(/b/, big)
rescue RangeError => e
  p e.message
end

off = Object.new
def off.to_int = 1
def off.to_str = raise("to_str called")
p "abc".byteindex(/b/, off)
p "abc".byterindex(/b/, off)
p "abc".byteindex("b", off)
p "abc".index("b", off)
p "abc".rindex("b", off)
p "abc".index(/b/, off)

def with_search(s, pat)
  s.index(pat)
  yield
end
"x" =~ /x/
with_search("b", /b/) { "z" =~ /z/ }
p $~[0]

# a negative offset counts from the length before to_int changed the String
s = +"abc"
grow = Object.new
grow.define_singleton_method(:to_int) { s.replace("xabc"); -3 }
p s.index("x", grow)
s = +"abc"
p s.rindex("a", grow)

# -2**63 fits the word: no match, no RangeError
p "abc".byteindex(/b/, -9223372036854775808), "abc".byterindex(/b/, -9223372036854775808)
begin
  "abc".byteindex(/b/, -9223372036854775809)
rescue RangeError => e
  p e.message
end

# a third argument rejects the call before to_int is called
noconv = Object.new
def noconv.to_int = raise("to_int called")
%i[byteindex byterindex index rindex].each do |m|
  begin
    "abc".send(m, "b", noconv, 0)
  rescue ArgumentError, NoMethodError
    p [m, :rejected]
  rescue => e
    p [m, e.message]
  end
end

# a Regexp search before the start clears $~; a String search leaves it
neg = Object.new
def neg.to_int = -4
"a" =~ /a/
p "abc".index(/b/, neg), $~
"a" =~ /a/
p "abc".rindex(/b/, neg), $~
"a" =~ /a/
p "abc".index("b", neg), $~[0]

# a pattern with to_str and a third argument is the same ArgumentError
pat = Object.new
def pat.to_str = "b"
p(("abc".index(pat, 0, 1) rescue [$!.class, $!.message]))
p(("abc".byteindex(pat, 0, 2) rescue [$!.class, $!.message]))
