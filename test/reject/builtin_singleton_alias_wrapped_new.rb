# A wrapped `new` is not supported: a class held as a value would run the builtin's.
class Time
  class << self
    def new_with(year) = [new_without(year)]
    alias_method :new_without, :new
    alias_method :new, :new_with
  end
end
p [Time].map { |k| k.new(2001) }.first.class
