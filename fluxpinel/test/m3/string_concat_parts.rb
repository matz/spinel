# String#concat and String#prepend with more than one part: the parts
# join first, and the receiver gets the encoding that they make. An
# Integer of concat is a codepoint, and one past 62 bits is a Bignum of
# CRuby, which is no character.

def show
  r = yield
  p [r, r.encoding]
rescue => e
  p [e.class, e.message]
end

show { c = "".b; c << "é"; c }
show { c = "".b; c.concat("é"); c }
show { c = "".b; c.concat("é", 256); c }
show { c = "".b; c.concat(256); c }
show { c = "".b; c.concat(65, "é"); c }
show { c = "a".b; c.concat("é"); c }
show { c = "a".b; c.concat("é", 256); c }
show { c = "\xff".b; c.concat("é"); c }
show { c = "".b; c.prepend("é", "x"); c }
show { c = +"x"; c.prepend(65); c }
show { c = +"x"; c.concat(c, c); c }
show { c = +"x"; c.prepend(c, "y"); c }
show { c = +"é"; c.concat("\xff".b); c }
show { c = +"x"; c.concat; c }
show { c = +"x"; c.concat(nil); c }
show { c = +"x"; c.concat(:sym); c }

# the last Fixnum of CRuby and the first Bignum
show { c = +"x"; c.concat(2**62 - 1); c }
show { c = +"x"; c.concat(2**62); c }
show { c = +"x"; c << (2**62 - 1); c }
show { c = +"x"; c << 2**62; c }
show { c = +"x"; c << -(2**62); c }
show { c = +"x"; c << -(2**62) - 1; c }

# a part with a to_str, and a frozen receiver
class Word
  def to_str = "word"
end
show { c = +"a "; c.concat(Word.new, "!"); c }

# each part in its turn: the error of a part comes before that of a
# Bignum after it, and the receiver does not change
class Loud
  def to_str = (puts "to_str"; "loud")
end
show { c = +"x"; c.concat(nil, 2**62); c }
show { c = +"x"; c.concat(2**62, nil); c }
kept = +"x"
show { kept.concat(Loud.new, 2**62); kept }
p kept

# more parts than a C stack holds
many = Array.new(5_000_000, "")
show { c = +"x"; c.concat(*many); c }
show { c = +"x"; c.prepend(*many); c }
many[-1] = 2**62
show { c = +"x"; c.concat(*many); c }
p Array.new(200_000, "ab").then { |parts| (+"x").concat(*parts).size }
show { c = "x".freeze; c.concat("y"); c }
show { c = "x".freeze; c << 2**62; c }
