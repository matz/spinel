# A nil written through a class's own attr_accessor to a class ivar that holds a Bignum reads back as nil.
# spinel: int64
class C
  @st = 2**70
  class << self; attr_accessor :st; end
end
p C.st
C.st = nil
p C.st, C.st.nil?
C.st = 2**71
p C.st
C.st = [nil, 1][ARGV.size]
p C.st
C.st = [1, nil][ARGV.size]
p C.st
