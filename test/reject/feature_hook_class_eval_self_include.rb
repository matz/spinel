# spinel: reject-unsupported: a mixin hook that mixes its module
# ... into a class it defines through class_eval, which fires the hook again, which may not end (CRuby: SystemStackError).
module Feature
  def self.append_features(base)
    super
    base.class_eval("class Inner; include Feature; end")
  end
end
class Host; include Feature; end
p :done
