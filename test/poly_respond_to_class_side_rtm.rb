# A class-side respond_to_missing? does not make respond_to? on a boxed
# builtin value (or an object of a class without one) raise: those reach
# Object#respond_to_missing?, which answers false.
class Base
  class << self
    def respond_to_missing?(method_name, include_private = false)
      method_name == :magic || super
    end
  end
end

class Plain
  def succ = 1
end

[3, "s", :sym, 1.5, nil, Plain.new].each do |x|
  p x.respond_to?(:nope)
  p x.respond_to?(:succ)
  p x.respond_to?(:nope, true)
end
p Base.respond_to?(:magic)
p Base.respond_to?(:other)
