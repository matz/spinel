# A visibility call whose name the run computes is not supported on the saved name.
class Time
  class << self
    def at_with(*args) = at_without(*args)
    alias_method :at_without, :at
    alias_method :at, :at_with
    private(:at_without.to_sym)
  end
end
p((Time.at_without(0) rescue $!.class))
