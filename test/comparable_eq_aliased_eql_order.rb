# Which == `alias eql? ==` names follows the program's order and the
# class's own ancestors.

# an == in a later body of the class, or of its superclass, is not it
class Later
  include Comparable
  def <=>(o) = 0
  def hash = 0
  alias eql? ==
end
class Later
  def ==(o) = false
end
p({ Later.new => 1 }[Later.new], Later.new == Later.new)
class Sup
  include Comparable
  def <=>(o) = 0
  def hash = 0
end
class Sub < Sup
  alias eql? ==
end
class Sup
  def ==(o) = false
end
class SubAfter < Sup
  alias eql? ==
end
p({ Sub.new => 1 }[Sub.new], { SubAfter.new => 1 }[SubAfter.new])

# a subclass nested in its superclass's body, ahead of the include and after it
class Outer
  class Inner < Outer
    def <=>(o) = 0
    def hash = 0
    alias eql? ==
  end
  include Comparable
  class Inner2 < Outer
    def <=>(o) = 0
    def hash = 0
    alias eql? ==
  end
end
p({ Outer::Inner.new => 1 }[Outer::Inner.new], { Outer::Inner2.new => 1 }[Outer::Inner2.new])

# Comparable 17 superclasses up
class K0; include Comparable; def <=>(o) = 0; def hash = 0; end
class K1 < K0; end
class K2 < K1; end
class K3 < K2; end
class K4 < K3; end
class K5 < K4; end
class K6 < K5; end
class K7 < K6; end
class K8 < K7; end
class K9 < K8; end
class K10 < K9; end
class K11 < K10; end
class K12 < K11; end
class K13 < K12; end
class K14 < K13; end
class K15 < K14; end
class K16 < K15; end
class K17 < K16; end
class K17; alias eql? ==; end
p({ K17.new => 1 }[K17.new])

# another namespace's class of the same name
module M
  class Pt; include Comparable; end
end
class Pt; end
class PtKid < Pt
  def <=>(o) = 0
  def hash = 0
  alias eql? ==
end
p({ PtKid.new => 1 }[PtKid.new])
