# spinel: reject-unsupported: recursive mixin hook
module A
  def self.included(base)
    base.include B
  end
end
module B
  def self.included(base)
    base.include A
  end
end
class C
  include A
end
