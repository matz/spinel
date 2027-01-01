# Regexp.timeout answers what Regexp.timeout= was given, as a Float.
def t
  p yield
rescue ArgumentError, TypeError => e
  p [e.class, e.message]
end
t { Regexp.timeout }
t { Regexp.timeout = 1 }
t { Regexp.timeout }
t { Regexp.timeout = 2.5; Regexp.timeout }
t { Regexp.timeout = Rational(1, 4); Regexp.timeout }
t { Regexp.timeout = 0 }
t { Regexp.timeout = -1 }
t { Regexp.timeout = "1" }
t { Regexp.timeout }
t { Regexp.timeout = 1e-12; Regexp.timeout }
t { Regexp.timeout = 3; Regexp.send(:timeout) }
t { Regexp.timeout = nil; Regexp.timeout }
t { Regexp.send(:timeout=) }
t { Regexp.send(:timeout, 1) }
t { Regexp.send(:timeout=, 1, 2) }
t { Regexp.timeout }
a = [5]
t { Regexp.send(:timeout=, *a); Regexp.timeout }
t { Regexp.public_send(:timeout=, *[6]); Regexp.timeout }
t { Regexp.send(:timeout=, *[]) }
t { Regexp.send(:timeout=, *[1, 2]) }
t { Regexp.send(:timeout=, *a, 2) }
t { Regexp.send(:timeout, *[]) }
t { Regexp.send(:timeout, *a) }

# an empty `**h` passes no argument, one with a key passes the Hash
none = {}
one = { a: 1 }
Regexp.send(:timeout=, *[4], **none)
p Regexp.timeout
Regexp.send(:timeout=, 5, **none)
p Regexp.timeout, Regexp.send(:timeout, **none), Regexp.send(:timeout, *[], **none)
[-> { Regexp.send(:timeout=, *[4], **one) }, -> { Regexp.send(:timeout=, *[1, 2], **none) },
 -> { Regexp.send(:timeout=, **none) }, -> { Regexp.send(:timeout, **one) }].each do |f|
  f.call
rescue ArgumentError => e
  p e.message
end
Regexp.timeout = nil
