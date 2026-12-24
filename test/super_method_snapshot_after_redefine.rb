class Base; def hi = :base; end
class Mid < Base; def hi = [:mid, super]; end
class Leaf < Mid; def hi = [:leaf, super]; end
um = Leaf.instance_method(:hi)
sm = um.bind(Leaf.new).super_method
p sm.call
class Mid; def hi = [:mid2, super]; end
p sm.call
