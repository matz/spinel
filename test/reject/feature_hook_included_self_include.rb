# spinel: reject-unsupported: a mixin hook that mixes its module
# ... the same through included.
module Feature
  def self.included(base)
    base.class_eval("class Inner; include Feature; end")
  end
end
class Host; include Feature; end
p :done
