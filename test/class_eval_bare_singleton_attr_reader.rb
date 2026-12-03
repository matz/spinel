# A receiverless call in a class_eval or module_eval block on a constant
# reaches a reader that `class << self` (or a superclass's) declares.
class Settings
  @level = 3
  @label = "base"
  class << self
    attr_accessor :level
    attr_reader :label
  end
end

class Child < Settings
  @level = 7
end

module Registry
  @items = [:a, :b]
  class << self
    attr_reader :items
  end
end

p Settings.class_eval { level }
p Settings.class_eval { [label, level + 1] }
Settings.class_eval { self.level = level * 2 }
p Settings.level
p Child.class_eval { level }
p Child.class_eval { label }
p Registry.module_eval { items.size }
v = Settings.class_exec(10) { |n| level + n }
p v
