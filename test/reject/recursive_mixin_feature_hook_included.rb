# spinel: reject-unsupported: recursive mixin feature hook
module Feature
  def self.append_features(base)
    super
  end
  def self.included(base)
    base.include Feature
  end
end
class First
  include Feature
end
