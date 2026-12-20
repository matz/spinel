# A method the program adds to NilClass runs for a receiver that may hold
# nil, an Integer or a Bignum when it holds nil, and Integer's method runs
# for the numbers.
# spinel: int64

$word = +"a"
class NilClass
  def word = $word
end
class Integer
  def word = +"number #{self}"
end

r = ARGV.size > 99 ? 8 : nil
r = 1 << 70 if ARGV.size > 99
p r.word.equal?($word)
p r.word

def pick(flag, big)
  r = flag ? 8 : nil
  r = 1 << 70 if big
  r
end

def grow(flag, big)
  w = pick(flag, big).word
  w << "!"
  w
end

p grow(false, false), $word
p grow(true, false)
p grow(true, true)

def describe(v) = v.word
p describe(nil).equal?($word)
p describe(1 << 66)
