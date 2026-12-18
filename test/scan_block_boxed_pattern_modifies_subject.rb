# A scan block that changes the String under the scan raises CRuby's
# "string modified" when the pattern's local holds a Regexp or a String.
s = +"ab"
acc = []
re = /./
re = "x" if ARGV.size > 99
begin
  s.scan(re) { |m| acc << m; s << "z" if acc.size == 1 }
rescue RuntimeError => e
  p e.message
end
p acc
x = +"abc"
n = x.size
acc = []
x.scan(re) { |m| acc << m + n.to_s }
p acc
