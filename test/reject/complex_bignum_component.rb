# A Complex holds an Integer part in sp_int: one past 64 bits has no place,
# so the construction is refused (a part made at run time is a RangeError).
# spinel: reject-conversion: a Complex component given an Integer past 64 bits
def big
  2**64
end
p Complex(big, 1).real
