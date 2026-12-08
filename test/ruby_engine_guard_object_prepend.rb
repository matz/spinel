# A RUBY_ENGINE guard is folded when a program prepends a namespaced module
# to Object and Array (Active Support's core_ext/object/json.rb prepends
# ActiveSupport::ToJsonWithActiveSupportEncoder): both are behind String
module ActiveSupport
  module ToJsonWithActiveSupportEncoder
    def to_json(options = nil) = "enc"
  end
end

Object.prepend(ActiveSupport::ToJsonWithActiveSupportEncoder)
Array.prepend(ActiveSupport::ToJsonWithActiveSupportEncoder)

class Time
  class << self
    if RUBY_ENGINE == "ruby"
      def at_with_coercion(*args) = at_without_coercion(*args)
      alias_method :at_without_coercion, :at
      alias_method :at, :at_with_coercion
    end
  end
end

p Time.at(0).utc.year, 1.to_json, [1].to_json
