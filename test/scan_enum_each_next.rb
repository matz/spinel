# str.to_enum(:scan, re).each { } runs scan with the block, so $~ is each
# match's; a next or break in the block takes the same path as in scan's own.

s = "<a><b><c>"
s.to_enum(:scan, /<(\w+)>/).each { next if $1 == "a"; puts $1 }
s.enum_for(:scan, /<(\w+)>/).each { |x| next if x == ["b"]; p x }

r = s.to_enum(:scan, /<(\w+)>/).each { |x| break x.first * 2 if x == ["b"]; p x }
p r
r = s.to_enum(:scan, /<(\w+)>/).each { |x| next }
p r

def first_long(s) = s.to_enum(:scan, /\w+/).each { |w| return w if w.size > 2 }
p first_long("ab cde fg")

# a tag matcher that skips self-closing tags
TAG = %r{<(/?)(\w+)(/?)>}
out = []
"<div><br/><p>t</p></div>".to_enum(:scan, TAG).each do
  m = Regexp.last_match
  next unless m[3].empty?
  out << [m[1] + m[2], m.pre_match.bytesize]
end
p out
