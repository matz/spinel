# --ext-class fixture: a subclass of Numeric has the methods that
# builtins/numeric.rb gives Numeric. Those take their self boxed, which the
# host's table passes on (numeric_sub_host.c).
module ExtNumeric
  class Meters < Numeric
    def initialize(n) = @n = n
    def to_i = @n
    def -@ = Meters.new(-@n)
    def <(other) = @n < other
    def ==(other) = @n == other
    def inspect = "#{@n} m"
  end

  #: (Integer) -> untyped
  def self.make(n) = Meters.new(n)
end
