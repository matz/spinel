# `**` of a number that may be nil by a boxed exponent: nil has no `**`.
def pow(x)
  p(x ** [3.0, []][0])
rescue NoMethodError => e
  p e.class
end
pow(2.0)
pow(nil)
def ipow(x)
  p(x ** [2, "s"][0])
rescue NoMethodError => e
  p e.message
end
ipow(3)
ipow(nil)
