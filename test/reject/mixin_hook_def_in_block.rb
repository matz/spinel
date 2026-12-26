# The include is in a block whose condition never holds: refused.
module M
  def self.included(base)
    base.class_eval { def zz; end }
  end
end
class K
  3.times { |i| include M if i == 5 }
end
p K.method_defined?(:zz)
