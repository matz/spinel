# spinel: reject-unsupported: recursive mixin feature hook
module Feature
  def self.append_features(base)
    unless $entered
      $entered = true
      base.include Feature
    end
    super
  end
  def tag = :ok
end
class First
  include Feature
end
p First.new.tag
