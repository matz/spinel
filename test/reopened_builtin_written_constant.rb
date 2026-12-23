# A constant of a builtin's name that the program writes itself, by a form of
# assignment or under a qualified name, is the one a bare read finds.
class Regexp
  module Operator
    MULTILINE = 1
    MULTILINE += 16
    def self.f = MULTILINE
  end
  module Targets
    self::IGNORECASE, x = 17, 0
    def self.f = IGNORECASE
  end
  module Or
    self::EXTENDED ||= 18
    def self.f = EXTENDED
  end
  module Untouched
    def self.f = NOENCODING
  end
end
p Regexp::Operator.f, Regexp::Targets.f, Regexp::Or.f, Regexp::Untouched.f

# a builtin's own name shadowed inside it
class Float
  Float = String
  module Shadowed
    def self.f = MAX > 1000
  end
end
p Float::Shadowed.f
