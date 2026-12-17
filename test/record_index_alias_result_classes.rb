A = Struct.new(:x)
B = Data.define(:x)
class << A
  alias saved []
end
class << B
  alias saved []
end
def read(first)
  (first ? A.saved(2) : B.saved(3)).x
end
p read(true)
p read(false)
