# The offset of index, rindex, byteindex and byterindex converts by to_int
# (to_str is the pattern's alone), and an offset past the word raises
# RangeError

[[:byteindex, 2**100], [:byterindex, 2**100], [:byteindex, -(2**100)], [:index, 2**100]].each do |m, o|
  begin
    p "abc".send(m, /b/, o)
  rescue RangeError => e
    p [m, e.class, e.message]
  end
end

big = Object.new
def big.to_int = 2**100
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
p "abc".byteindex(/b/, -(2**63)), "abc".byterindex(/b/, -(2**63))
begin
  "abc".byteindex(/b/, -(2**63) - 1)
rescue RangeError => e
  p e.message
end
