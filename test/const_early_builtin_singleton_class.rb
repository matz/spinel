# As const_early_builtin_constructor, defined in the builtin's singleton class.
class << Array
  def new(value) = defined?(CEBS_LATE) ? CEBS_LATE : -1
end

CEBS_RESULT = Array.new(2)
CEBS_LATE = 5
p CEBS_RESULT, CEBS_LATE
