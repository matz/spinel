# spinel: reject-unsupported: (CallNode `dvstamp`)
# A visibility call in a reopen whose names the run makes (`private(*NAMES)`)
# may change the visibility of the def before a later def. A call on a
# Bignum ahead of the later def is refused.
NAMES = [:dvstamp]
class Integer
  def dvstamp = :a
end
class Integer
  private(*NAMES)
end
p(((2**70).dvstamp rescue $!.class))
module DVScope
  class ::Integer
    def dvstamp = :c
  end
end
p((2**70).dvstamp)
