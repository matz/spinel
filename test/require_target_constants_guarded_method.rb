# A method that String defines only where the builtin has none changes no required path
class String
  unless method_defined?(:capitalize)
    def capitalize = "mine"
  end
end
require_relative "fixtures/require_target_constants_changed/name_" + RUBY_ENGINE.capitalize
