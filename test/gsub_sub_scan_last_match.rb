# gsub, sub, scan and their bang forms leave `$~` at their last match, or nil
# when nothing matched, whether the pattern is a String or a Regexp. A String
# pattern's `$~.regexp` is the String escaped into a Regexp. Inside a block,
# `$~` is that turn's match. A method doing one, or another String search
# whose pattern may be a Regexp, keeps its caller's `$~`, and
# slice!, index and the other String-pattern searches leave `$~` alone. A match
# the block makes does not change what gsub and scan leave, but a sub or a
# break leaves the block's.
# spinel: gc-minor
def md(m) = m.nil? ? nil : [m[0], m.regexp, m.pre_match, m.post_match, m.begin(0)]

'he[[o'.gsub('[', ']')
p $~.regexp, $~[0], $&, $`, $'

s = "he[[o"
pat = "["
"xx" =~ /x/; s.gsub(pat, "]"); p md($~)
"xx" =~ /x/; s.gsub("z", "]"); p md($~)
"xx" =~ /x/; s.sub(pat, "]"); p md($~)
"xx" =~ /x/; s.sub("z", "]"); p md($~)
"xx" =~ /x/; t = +"he[[o"; t.gsub!("[", "]"); p md($~)
"xx" =~ /x/; t = +"he[[o"; t.sub!("z", "]"); p md($~)
"xx" =~ /x/; s.scan("["); p md($~)
"xx" =~ /x/; s.scan("z"); p md($~)
"xx" =~ /x/; s.sub("[", "[" => "<"); p md($~)
"abc".gsub("", "-"); p $~.begin(0)
"abc".scan(""); p $~.begin(0)

s.scan("[") { |x| p md($~) }
p md($~)
r = "a-b-c".scan("-") { |x| p $~.begin(0) }
p r
p s.gsub("[") { |x| p md($~); "]" }
p md($~)
"xx" =~ /x/; s.gsub("z") { |x| "]" }; p md($~)
t = +"he[[o"; t.sub!("[") { |x| p md($~); "]" }; p md($~)
v = [1, "he[[o"][1]
v.scan("[") { |x| p $~.begin(0) }
v.gsub("[", "]"); p md($~)

"xx" =~ /x/; s.gsub(/\[/, "]"); p md($~)
"xx" =~ /x/; s.gsub(/z/, "]"); p md($~)
"xx" =~ /x/; s.sub(/\[/, "]"); p md($~)
"xx" =~ /x/; "a1b22".scan(/(\d)(\d)?/); p md($~), $1, $2
"xx" =~ /x/; s.gsub(/\[/) { |x| "]" }; p md($~)
"xx" =~ /x/; s.gsub(/[\[o]/, "[" => "<", "o" => "0"); p md($~)
"xx" =~ /x/; t = +"he[[o"; t.sub!(/\[/, "]"); p md($~)

def esc(s) = s.gsub("&", "&amp;")
def any_gsub(s, pat) = s.gsub(pat, "#")
"xx" =~ /x/
p esc("a&b"), any_gsub("a.b", "."), any_gsub("a.b", /\./), md($~)

def at_index(s, pat) = s.index(pat, 2)
def at_rindex(s, pat) = s.rindex(pat)
def at_match(s, pat) = s.match(pat)
def at_eqt(s, pat) = s =~ pat
def at_aref(s, pat) = s[pat]
def at_slice(s, pat) = s.slice(pat)
def at_slice_bang(s, pat) = (+s).slice!(pat)
def at_partition(s, pat) = s.partition(pat)
def at_rpartition(s, pat) = s.rpartition(pat)
def at_start(s, pat) = s.start_with?(pat)
def at_byteindex(s, pat) = s.byteindex(pat)
def at_byterindex(s, pat) = s.byterindex(pat)
def at_byteindex_lit(s) = s.byteindex(/\d/, 2)
def at_byterindex_lit(s) = s.byterindex(/\d/)
def at_slice_bang_lit(s) = (+s).slice!(/\d/)
pats = [/\d/, "b"]
%i[at_index at_rindex at_match at_eqt at_aref at_slice at_slice_bang at_partition at_rpartition
   at_start at_byteindex at_byterindex].each do |m|
  "xx" =~ /x/
  r = send(m, "a1b2", pats[0])
  p [m, r, $~ && $~[0]]
end
"xx" =~ /x/
p at_index("a1b2", "b"), at_byteindex_lit("a1b2"), at_byterindex_lit("a1b2"), at_slice_bang_lit("a1b2"), md($~)

"xx" =~ /x/
u = +"he[[o"; u.slice!("[")
"he[[o".index("["); "he[[o".partition("["); "he[[o".split("[")
p u, md($~)

def other = "zz" =~ /(z)/   # keeps its own `$~`
boxed = [1, "he[[o"][1]
[/\[/, "[", /(\[)(o)?/, ""].each do |q|
  "xx" =~ /x/; s.gsub(q) { "zz" =~ /(z)/; "]" }; p [md($~), $1, $2]
  "xx" =~ /x/; t = +"he[[o"; t.gsub!(q) { "zz" =~ /(z)/; "]" }; p [md($~), $1, t]
  "xx" =~ /x/; s.scan(q) { "zz" =~ /(z)/ }; p [md($~), $1, $2]
  "xx" =~ /x/; s.scan(q) { x = $~[0]; "zz" =~ /(z)/; x }; p [md($~), $1, $2]
  "xx" =~ /x/; boxed.gsub(q) { "zz" =~ /(z)/; "]" }; p [md($~), $1, $2]
  "xx" =~ /x/; boxed.scan(q) { "zz" =~ /(z)/ }; p [md($~), $1, $2]
end
s.scan("[") { "zz" =~ /z/ }; p md($~)
s.scan("[") { x = $~[0]; "zz" =~ /z/; x }; p md($~)
s.scan(/\[/) { "zz" =~ /z/ }; p md($~)
s.scan(/(\[)/) { "zz" =~ /z/ }; p md($~), $1
boxed.scan("[") { "zz" =~ /z/ }; p md($~)
boxed.scan("[") { x = $~[0]; "zz" =~ /z/; x }; p md($~)
boxed.scan(/\[/) { "zz" =~ /z/ }; p md($~)
s.gsub(/e\K\[/) { "zz" =~ /z/; "]" }; p md($~)
s.scan(/e\K\[/) { "zz" =~ /z/ }; p md($~)
s.gsub("[") { "zz" =~ /z/; "]" }; p md($~)
re = Regexp.new("(\\[)")
s.scan(re) { x = $1; "zz" =~ /z/; x }; p md($~), $1
s.gsub(/\[/) { $~ = nil; "]" }; p md($~)
s.gsub(/\[/) { other; "]" }; p md($~)
p s.gsub(/[a-z]+/) { |w| w.gsub(/[eo]/) { |c| c =~ /e/; c.upcase } }, md($~)
pr = proc { |x| "zz" =~ /z/; "k" }
p s.gsub(/\[/, &pr), md($~)
s.scan("[", &pr); p md($~)
s.sub(/\[/) { "zz" =~ /z/; "]" }; p md($~)
s.scan(/\[/) { "zz" =~ /z/; break }; p md($~)
s.scan("[") { "zz" =~ /z/; break }; p md($~)
begin
  s.gsub(/\[/) { "zz" =~ /z/; raise "out" }
rescue RuntimeError
  p md($~)
end

# A block that changes the scanned String in place: the last match is searched
# for in the String as it is then.
w = +"abcb"; w.scan(/b/) { w.upcase! }; p md($~)
w = +"abcb"; w.scan(/(b)/) { w.upcase! }; p md($~), $1
w = +"abcb"; w.scan(/b/) { w.setbyte(0, 122) }; p md($~), $~.pre_match
