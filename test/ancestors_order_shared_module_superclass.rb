module Base; def hi = "base"; end
module Mid; include Base; def hi = "mid>" + super; end
class K; include Base; def hi = "K>" + super; end
class K2 < K; include Mid; end
p K2.ancestors.take(4)
p K2.new.hi
p K2.include?(Base), K2.new.is_a?(Mid)
p K2.instance_method(:hi).owner
