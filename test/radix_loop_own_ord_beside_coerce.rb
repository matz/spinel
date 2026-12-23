# spinel: int64
# A byte-radix loop whose addend is the program's String#ord answering an
# Integer literal grows into a Bignum, also beside a class with coerce.
class String
  def ord = 1152921504606846976
end

def via_ord
  n = 0; i = 0
  while i < 2; n = n * 256 + "a".ord; i += 1; end
  n
end

p via_ord

class Other
  def coerce(x)
    nil
  end
end
