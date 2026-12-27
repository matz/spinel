# spinel: int64
# Integer(v, exception: false) on a value read out of a mixed Array: an
# Integer, a big one that fits once divided, a numeric String and a bad one.
vals = [2 ** 70, "3", 7, "zz", 2.5, nil]
p Integer(vals[0] / 2 ** 10, exception: false)
p Integer(vals[1], exception: false)
p Integer(vals[2], exception: false)
p Integer(vals[3], exception: false)
p Integer(vals[4], exception: false)
p Integer(vals[5], exception: false)
p Integer([2 ** 40].first, exception: false)
# One past an sp_int converts too, so the answer is never nil (without
# --int-overflow=promote the run raises RangeError, as Integer(v) does).
begin
  r = Integer(vals[0], exception: false)
  p r == 2 ** 70
rescue RangeError
  p true
end
