# The value of an op-assign on a global holding a Bignum is the Bignum
# stored back.
$gob_s = 10
x = ($gob_s -= 2**63)
p x
$gob_t = 1
y = ($gob_t += 2**64)
p y
p $gob_t
$gob_u = 2**65
z = ($gob_u *= 3)
p z
p(($gob_u -= 1) + 1)
class GobCounter
  @@n = 5
  def self.bump = (@@n += 2**70)
end
p GobCounter.bump
