# spinel: int64
# A program's own Integer#bit_length is called for a Bignum receiver after
# its def; the call ahead of the def runs the builtin method.
p (2 ** 100).bit_length

class Integer
  def bit_length = :mine
end

p (2 ** 100).bit_length
p (-(3 ** 400)).bit_length
p 255.bit_length
