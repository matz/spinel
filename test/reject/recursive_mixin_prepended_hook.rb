# spinel: reject-unsupported: recursive mixin hook
module M
  def self.prepended(base)
    base.prepend M
  end
end
class C
  prepend M
end
