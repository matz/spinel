# Integer#chr on a value typed Bignum that is a Fixnum to CRuby: x may grow
# past the word, so x % 95 + 32 is typed Bignum, but its value is a
# character. It raised "bignum out of char range".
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
