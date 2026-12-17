# Regexp.last_match(k) and $~[k] with k held boxed: a String or a Symbol
# names a group, an Integer is its index.
"ab" =~ /(?<x>b)/
n = "x"
n = 1 if ARGV.size > 99
p Regexp.last_match(n)
p $~[n]
s = :x
s = 1 if ARGV.size > 99
p Regexp.last_match(s)
p $~[s]
t = "x"
t = :x if ARGV.size > 99
p Regexp.last_match(t)
i = 1
i = "x" if ARGV.size > 99
p Regexp.last_match(i), $~[i]
"ab" =~ /(?<x>b)/
n = "zz"
n = 1 if ARGV.size > 99
begin
  p Regexp.last_match(n)
rescue IndexError => e
  p e.message
end
begin
  p $~[n]
rescue IndexError => e
  p e.message
end
"q" =~ /z/
m = "x"
m = 1 if ARGV.size > 99
p Regexp.last_match(m)
