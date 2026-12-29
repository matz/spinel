# frozen_string_literal: true

module ExtM
  def ext_m; end
  private
  def ext_priv; end
end

module PreM
  def pre_m; end
end

class A
  class << self
    def pub_a; end
    private
    def priv_a; end
    protected
    def prot_a; end
  end
end

class B < A
  extend ExtM
  class << self
    prepend PreM
    def pub_b; end
    private
    def priv_b; end
  end
end

sc = B.singleton_class
p inherited_false: [
  sc.method_defined?(:pub_a, false),
  sc.public_method_defined?(:pub_a, false),
  sc.private_method_defined?(:priv_a, false),
  sc.protected_method_defined?(:prot_a, false),
  sc.method_defined?(:ext_m, false),
  sc.private_method_defined?(:ext_priv, false),
  sc.method_defined?(:pre_m, false),
]
p own_false: [
  sc.method_defined?(:pub_b, false),
  sc.public_method_defined?(:pub_b, false),
  sc.private_method_defined?(:priv_b, false),
  A.singleton_class.private_method_defined?(:priv_a, false),
]
p inherited_true: [
  sc.method_defined?(:pub_a, true),
  sc.public_method_defined?(:pub_a, true),
  sc.private_method_defined?(:priv_a, true),
  sc.protected_method_defined?(:prot_a, true),
  sc.method_defined?(:ext_m, true),
  sc.private_method_defined?(:ext_priv, true),
  sc.method_defined?(:pre_m, true),
]

# Builtin class singleton_class with inherit = false vs true
class MyFile < File; end
p builtin_sc: [
  File.singleton_class.method_defined?(:exist?, false),
  File.singleton_class.method_defined?(:open, false),
  File.singleton_class.method_defined?(:open, true),
  MyFile.singleton_class.method_defined?(:exist?, false),
  MyFile.singleton_class.method_defined?(:exist?, true),
  Kernel.singleton_class.method_defined?(:puts, false),
  Kernel.singleton_class.private_method_defined?(:puts, false),
]

# Undef'd own method on singleton_class
class C < A
  class << self
    undef_method :pub_a
  end
end
p undef_sc: [
  C.singleton_class.method_defined?(:pub_a, false),
  C.singleton_class.method_defined?(:pub_a, true),
]
