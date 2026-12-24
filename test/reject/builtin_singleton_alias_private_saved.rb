# A visibility call on the name that saved the builtin is not supported, its name a splat too.
class Time
  class << self
    def at_with(*args) = at_without(*args)
    alias_method :at_without, :at
    alias_method :at, :at_with
    private(*[:at_without])
  end
end
p((Time.at_without(0) rescue $!.class))
