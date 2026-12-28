# A `next` in an iterator's block may skip the mixin, though the block
# runs. A hook that defines a method is refused there.
module M
  def self.included(base)
    base.class_eval { def zz = 1 }
  end
end

class K
  [1, 2].each { |i| next if i < 5; include M }
end
p K.method_defined?(:zz)
