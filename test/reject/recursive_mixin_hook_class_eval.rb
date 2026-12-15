# spinel: reject-unsupported: recursive mixin hook
module M
  def self.included(base)
    base.class_eval("include M")
  end
end
class C
  include M
end
