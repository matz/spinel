# A loop whose block writes a local of its own (w): each run of the block
# has its own, which define_method's block captures apart; unrolled copies
# would share one. The loop is left as written.
module Params
  def param(name, type = nil, **opts) = attr_accessor(name)
end
class C
  extend Params
  [[:a, 1], [:b, 2]].each do |name, v|
    param(name)
    w = v * 10
    define_method(:"#{name}_w") { w }
  end
end
p C.new.a_w, C.new.b_w
