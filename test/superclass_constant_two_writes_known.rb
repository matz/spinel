# A superclass constant that the program writes twice, where the class is
# known all the same: both writes give one class, or they are the constants
# of two modules, or of a module and the top level.
class Fast; def hi = :fast; end
class Slow; def hi = :slow; end

if ARGV.empty?
  Same = Fast
else
  Same = Fast
end
class A < Same; end
p A.superclass, A.new.hi

module Pick
  if ARGV.empty?
    Impl = Fast
  else
    Impl = Slow
  end
end
module Own
  Impl = Slow
  class B < Impl; end
end
p Own::B.superclass, Own::B.new.hi, Pick::Impl

Top = Slow
module Lib
  Top = Fast if ARGV.empty?
end
class C < Lib::Top; end
p C.superclass, C.new.hi, Top
