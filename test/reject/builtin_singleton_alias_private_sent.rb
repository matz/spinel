# A visibility word sent to the class as a String is not supported on the saved name either.
class Time
  class << self
    def at_with(*args) = at_without(*args)
    alias_method :at_without, :at
    alias_method :at, :at_with
    send("private", :at_without)
  end
end
p((Time.at_without(0) rescue $!.class))
