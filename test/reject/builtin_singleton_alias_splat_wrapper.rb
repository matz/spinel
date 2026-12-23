# Only Time.at takes what a wrapper forwards: a splat into another builtin class method is not supported.
class Time
  class << self
    def now_with(*args) = now_without(*args)
    alias_method :now_without, :now
    alias_method :now, :now_with
  end
end
p Time.now.class
