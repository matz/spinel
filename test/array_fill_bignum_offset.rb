# spinel: int64
# Array#fill with a Bignum start or length: CRuby's RangeError, and the C builds.
a = [1, 2, 3]
begin
  a.fill(0, 1, 2**64)
rescue RangeError => e
  p e.class
end
begin
  a.fill(0, 2**70)
rescue RangeError => e
  p e.class
end
p a.fill(9, 1, 1)
