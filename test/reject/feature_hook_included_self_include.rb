# spinel: reject-unsupported: recursive mixin hook
# ... the same through included.
module Feature
  def self.included(base)
    base.class_eval("class Inner; include Feature; end")
  end
end
class Host; include Feature; end
p :done
