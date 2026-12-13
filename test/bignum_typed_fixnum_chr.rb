# Integer#chr on a value typed Bignum that is a Fixnum to CRuby: x may grow
# past the word, so x % 95 + 32 is typed Bignum, but its value is a
# character. It raised "bignum out of char range". String#<< and #concat
# take such a value as the same codepoint; they raised TypeError.
x = 3
w = 2
while w > 0
  w -= 1
  x *= x
end
p (x % 95 + 32).chr
p (x - 16).chr(Encoding::UTF_8)
p (x - 16).chr("BINARY")
p (x * 4096).chr(Encoding::UTF_8)
begin
  p (x + 300).chr
rescue RangeError => e
  p e.message
end
begin
  p (x - 82).chr
rescue RangeError => e
  p e.message
end
z = x
4.times { z *= z }
begin
  p z.chr
rescue RangeError => e
  p e.message
end
begin
  p z.chr(Encoding::UTF_8)
rescue RangeError => e
  p e.message
end
n = z if ARGV.size > 0
begin
  p n.chr
rescue NoMethodError => e
  p e.message
end
begin
  p n.chr(Encoding::UTF_8)
rescue NoMethodError => e
  p e.message
end
s = +""
s << (x % 95 + 32) << (x - 16)
p s
s.concat(x - 16, x % 95 + 32)
p s
b = "".b
b << (x % 95 + 32)
p b, b.encoding
begin
  b << (x + 300)
rescue RangeError => e
  p e.message
end
begin
  s << (x - 82)
rescue RangeError => e
  p e.message
end
begin
  s << z
rescue RangeError => e
  p e.message
end
begin
  b.concat(z)
rescue RangeError => e
  p e.message
end
begin
  s << n
rescue TypeError => e
  p e.message
end
begin
  s << (x - 79) ** 62
rescue RangeError => e
  p e.message
end
w = ARGV.size > 0 ? "str" : z
begin
  s << w
rescue RangeError => e
  p e.message
end
begin
  b.concat(w, w)
rescue RangeError => e
  p e.message
end
c = "".b
c.concat("é", x + 175)
p c, c.encoding
r = ARGV.size > 0 ? :sym : "".b
r << (x % 95 + 32)
r.concat("é", x + 175)
p r
p s, b
