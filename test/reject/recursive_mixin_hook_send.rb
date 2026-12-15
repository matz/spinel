# spinel: reject-unsupported: recursive mixin hook
module M
  def self.included(base)
    base.send(:include, M)
  end
end
class C
  include M
end
