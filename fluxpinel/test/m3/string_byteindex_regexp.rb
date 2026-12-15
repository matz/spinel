s = "héllo wörld"
p s.byteindex("l"), s.byteindex("l", 4), s.byteindex("ö"), s.byteindex("z"), s.byteindex("l", -3), s.byteindex("", 3), s.byteindex("", 13)
p s.byteindex(/l+/), s.byteindex(/o/, 5), $~ && $~[0], $~ && $~.begin(0), s.byteindex(/z/), $~
p s.byteindex(/ö/, -5), $~.pre_match
begin; s.byteindex("l", 2); rescue => e; p e.class, e.message; end
begin; s.byteindex(/l/, 2); rescue => e; p e.class, e.message; end
p s.byteindex("l", 100), s.byteindex("l", -100), s.byteindex("", 12)
begin; s.byteindex(1); rescue => e; p e.class, e.message; end
begin; s.byteindex("l", "x"); rescue => e; p e.class, e.message; end
p s.byterindex("l"), s.byterindex("l", 4), s.byterindex("o"), s.byterindex("z"), s.byterindex(/l+/), $~[0], s.byterindex(/o/, 5)
begin; s.byterindex("l", 2); rescue => e; p e.class, e.message; end
p s.byterindex("", 3), s.byterindex("l", -3), s.byterindex(/z/), $~, s.byterindex("l", -100)
p "".byteindex(""), "".byterindex(""), "abc".byterindex("c", 2), "abc".byterindex("", 5)
p "あいう".byteindex("い"), "あいう".byterindex("い")
begin; "あいう".byteindex("い", 1); rescue => e; p e.message; end
begin; "あいう".byterindex("い", 1); rescue => e; p e.message; end
x = "abc".b
p x.byteindex("b".b), "ab".byteindex(nil) rescue p $!.class
"abcabc".byteindex(/b/); p $~.pre_match
"xyz".byteindex(/q/); p $~
"xyz".byterindex(/y/); p $~[0]
p "gsub me".gsub(/m/) { "M" + "xmx".byteindex(/m/).to_s }

# $~ is local to a method that searches with index or byteindex
def at_index(s, pat) = s.index(pat, 2)
def at_byteindex(s, pat) = s.byteindex(pat)
def at_slice(s, pat) = s[pat]
[:at_index, :at_byteindex, :at_slice].each do |m|
  "xx" =~ /x/
  r = send(m, "a1b2", /\d/)
  p [m, r, $~[0]]
end

# a method with an Integer index has no frame of its own; one that gets a Regexp does
IDX = [1, 2, 3]
def at_int(i) = IDX[i]
"xx" =~ /x/
at_int(1)
p $~[0]
RE = /\d/
def at_const(s) = s[RE]
"xx" =~ /x/
at_const("a1")
p $~[0]

# a pattern the call does not show: a keyword, a default, an assigned local
def find_kw(pat:) = "abc".byteindex(pat)
def find_dflt(pat = /c/) = "abc".byteindex(pat)
def find_asg(x)
  pat = x
  "abc".byteindex(pat)
end
def find_pos(pat) = "abc".byteindex(pat)
def find_eqq(pat) = pat === "abc"
"zz" =~ /z/
find_kw(pat: /b/)
p $~[0]
"zz" =~ /z/
find_dflt
p $~[0]
"zz" =~ /z/
find_asg(/a/)
p $~[0]
"zz" =~ /z/
find_pos(/c/)
p $~[0]
"zz" =~ /z/
find_pos("c")
p $~[0]

# the offset converts before the length is read
o = Object.new
s = +"abcdef"
o.define_singleton_method(:to_int) { s.replace("a"); 3 }
p s.byteindex(/./, o)
s = +"abcdef"
p s.byterindex(/./, o)

# an offset past the end
p "abc".byterindex(/b/, 100), $~[0]
p "abc".byteindex(/b/, 100), $~

# no String method of the receiver runs
class String
  def index(*) = :index
  def rindex(*) = :rindex
  def bytesize = :bytesize
  def byteslice(*) = :byteslice
  def length = :length
  def [](*) = :aref
end
p "abc".byteindex(/b/), "abcb".byterindex(/b/), "abc".byterindex(/b/, 1)

# a method that matches and yields to a block that matches
def each_m
  "inner" =~ /n+/
  yield
  $~[0]
end
"top" =~ /t/
r = each_m { "blk" =~ /b/ }
p r, $~[0]
def yielder
  "x" =~ /x/
  yield
end
yielder { p $~ }
