# An alias in a begin body with a rescue clause makes no method in a frozen
# class: it raises FrozenError there.
class Sealed
  LIMIT = [1].freeze
  def m = 1
  freeze
  begin
    alias n m
    alias o m
  rescue StandardError
  end
end
p Sealed.new.m, Sealed.new.respond_to?(:n), Sealed.new.respond_to?(:o)

class Outside
  def m = 1
end
Outside.freeze
class Outside
  begin
    alias n m
  rescue StandardError
  end
end
p Outside.new.respond_to?(:n)
