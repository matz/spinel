# A RUBY_ENGINE guard is folded when a program mixes a module into Object
# (Active Support's `Object.include(ToJsonWithActiveSupportEncoder)` beside
# core_ext/time/calculations.rb's `if RUBY_ENGINE == "ruby"` around Time.at's
# aliases): a module mixed in by include is behind String
module Encoder
  def to_json(options = nil)
    "x"
  end
end

module Tagged
  def tag = :tagged
end

Object.include(Encoder)

class Object
  include Tagged
end

class Time
  class << self
    if RUBY_ENGINE == "ruby"
      def at_with_coercion(*args)
        at_without_coercion(*args)
      end
      alias_method :at_without_coercion, :at
      alias_method :at, :at_with_coercion
    end
  end
end

p Time.at(0).utc.year
p 1.to_json, "s".tag
