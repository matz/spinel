class CustomStep
  def self.step = :class
end
def class_step?(value)
  value.step == :class
end
p class_step?(CustomStep)
p class_step?(1)
