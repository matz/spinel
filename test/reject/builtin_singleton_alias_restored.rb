# A rebound builtin class method bound again, here to the saved builtin, is not supported.
class Time
  class << self
    def at_with(*args) = at_without(*args) + 1
    alias_method :at_without, :at
    alias_method :at, :at_with
    alias_method :at, :at_without
  end
end
p Time.at(0).to_i
