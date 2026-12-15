# spinel: reject-unsupported: recursive mixin hook
module M
  def self.included(base)
    base.class_eval("module Sub; include M; end")
  end
end
class C
  include M
end
