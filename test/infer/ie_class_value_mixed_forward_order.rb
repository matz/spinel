# Dynamic TY_CLASS forwarding candidates: conflicting object-forward targets
# before a class-forward target must not stop ie_class_value_target from
# scanning and recording the class-evaluation target (tested in both orders).

class IeMixTargetA1; def tag = 1; end
class IeMixTargetB1; def tag = 2; end
class IeMixObjFwdA1; def self.run1(&b) = IeMixTargetA1.new.instance_eval(&b); end
class IeMixObjFwdB1; def self.run1(&b) = IeMixTargetB1.new.instance_eval(&b); end
class IeMixClsFwd1
  def self.tag = "cls1"
  def self.run1(&b) = instance_eval(&b)
end
class IeMixHost1
  def go
    k = ARGV.empty? ? IeMixClsFwd1 : (ARGV.size == 1 ? IeMixObjFwdA1 : IeMixObjFwdB1)
    k.run1 { [1].map { self } }
  end
end

class IeMixClsFwd2
  def self.tag = "cls2"
  def self.run2(&b) = instance_eval(&b)
end
class IeMixTargetA2; def tag = 1; end
class IeMixTargetB2; def tag = 2; end
class IeMixObjFwdA2; def self.run2(&b) = IeMixTargetA2.new.instance_eval(&b); end
class IeMixObjFwdB2; def self.run2(&b) = IeMixTargetB2.new.instance_eval(&b); end
class IeMixHost2
  def go
    k = ARGV.empty? ? IeMixClsFwd2 : (ARGV.size == 1 ? IeMixObjFwdA2 : IeMixObjFwdB2)
    k.run2 { [1].map { self } }
  end
end

puts "ok"
