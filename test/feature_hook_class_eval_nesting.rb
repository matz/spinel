# A feature hook that defines a class through class_eval, one level and
# two levels deep. A hook that defines a class mixing the module in again
# has no end (CRuby: SystemStackError) and the compiler refuses it.

module Inner1
  def self.append_features(base)
    super
    base.class_eval("class Inner; end")
  end
end

module Inner2
  def self.append_features(base)
    super
    base.class_eval("class Inner2; include Inner1; end")
  end
end

class Host; include Inner1; end
class Host2; include Inner1; end
p Host::Inner, Host2::Inner

class Top; include Inner2; end
p Top::Inner2, Top::Inner2.include?(Inner1), Top::Inner2::Inner
p Top.include?(Inner2), Top.include?(Inner1)

module Counted
  def self.append_features(base)
    super
    base.class_eval("def counted = :yes")
  end
end
class A1; include Counted; end
class A2; include Counted; end
p A1.new.counted, A2.new.counted
