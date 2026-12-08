# spinel: int64
# A program's own getbyte or bytes may answer more than a byte, so a short
# literal-bound loop that adds one grows into a Bignum as Ruby's Integer
# does, where a builtin byte read would leave it a machine integer
class Wide
  def getbyte(i) = 2**60 + i
  def bytes = [2**60, 2**61]
end

def via_getbyte(r)
  n = 0; i = 0
  while i < 2; n = n * 256 + r.getbyte(i); i += 1; end
  n
end

def via_bytes(r)
  n = 0; i = 0
  while i < 2; n = (n << 8) | r.bytes[i]; i += 1; end
  n
end

def via_string(s)
  n = 0; i = 0
  while i < 2; n = n * 256 + s.getbyte(i); i += 1; end
  n
end

p via_getbyte(Wide.new), via_bytes(Wide.new), via_string("\x01\x02")
