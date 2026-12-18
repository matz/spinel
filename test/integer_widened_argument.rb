# spinel: int64
def integer_from_widened(value)
  Integer(value)
end

def optional_integer_from_widened(value)
  Integer(value, exception: false)
end

p integer_from_widened(3171505571716611468830131104691)
p integer_from_widened(0)

p optional_integer_from_widened(3171505571716611468830131104691)
p optional_integer_from_widened(0)
