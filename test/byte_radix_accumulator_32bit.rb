# A four-byte reader needs 32 value bits, past a 32-bit target's machine
# Integer: there it grows into a Bignum, while a three-byte one stays an
# Integer on either target
def u32(s)
  n = 0; i = 0
  while i < 4; n = n * 256 + s.getbyte(i); i += 1; end
  n
end
def u24(s)
  n = 0; i = 0
  while i < 3; n = n * 256 + s.getbyte(i); i += 1; end
  n
end
s = "\xff\xfe\xfd\xfc".b
p u32(s), u24(s), u32(s).to_s(16), u24(s) + 1
