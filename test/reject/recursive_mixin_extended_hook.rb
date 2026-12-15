# spinel: reject-unsupported: recursive mixin hook
module M
  def self.extended(base)
    base.extend M
  end
end
class C
  extend M
end
