# A string class_eval in a `class << self` inside another `class << self`:
# the def it makes is not compiled, so the statement is refused.
class K
  class << self
    class << self
      class_eval "def meta = 9"
    end
  end
end
p K.singleton_class.meta
p K.respond_to?(:meta)
