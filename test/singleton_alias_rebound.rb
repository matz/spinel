# An alias in a singleton class that is bound again to another method takes the
# newest binding: after `alias saved name; alias saved new`, a third
# `alias saved name` was dropped as a repeat of the first, so C.saved made an
# object. A repeat of the newest pair is still left as it is.
class C
end
class << C
  alias saved name
  alias saved new
  alias saved name
  alias other new
  alias other new
  alias other inspect
  alias other new
end
p C.saved
p C.other.class
class D
end
class << D
  alias mk new
  alias mk name
end
class << D
  alias mk new
  alias mk new
end
p D.mk.class
S = Struct.new(:a)
class << S
  alias make []
  alias make new
  alias make []
end
p S.make(1).a
