# spinel: reject-unsupported: recursive mixin feature hook
module Feature
  def self.append_features(base)
    base.class_eval("include Feature")
    super
  end
  def tag = :ok
end
class First
  include Feature
end
p First.new.tag
