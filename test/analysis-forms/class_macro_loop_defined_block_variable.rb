# defined? of a loop's block variable in an unrolled copy: the copy binds it,
# so it answers "local-variable" as CRuby's block does, not "expression".
module Params
  def param(name, type = nil, **opts) = attr_accessor(name)
end
class C
  extend Params
  [[:a, 1], [:b, 2]].each do |name, v|
    param(name)
    define_method(:"#{name}_kind") { defined?(v) }
  end
  R = []
  [[:c, 1], [:d, 2]].each { |name, v| param(name); R << defined?(v) }
end
p C.new.a_kind, C::R
