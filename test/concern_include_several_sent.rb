# An include or prepend the program defines through send takes its arguments as one call.
module Hooked
  def self.append_features(base) = super
  def self.prepend_features(base) = super
end
module First; end
module Second; end

class Sent; end
Sent.singleton_class.send(:define_method, :include) { |*modules| p modules }
Sent.include(First, Second)

class Hidden; end
Hidden.singleton_class.__send__(:define_method, :prepend) { |*modules| p modules }
Hidden.prepend(First, Second)
