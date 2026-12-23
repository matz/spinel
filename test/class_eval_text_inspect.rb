# A loop's eval String may interpolate `inspect` of its element: a Symbol or
# a String of a plain name.
class Option
  VALID_TYPES = [:boolean, :numeric, :hash]

  attr_reader :type

  def initialize(type) = @type = type

  VALID_TYPES.each do |type|
    class_eval <<-RUBY, __FILE__, __LINE__ + 1
      def #{type}?
        self.type == #{type.inspect}
      end
    RUBY
  end

  ["left", "right"].each do |side|
    class_eval "def #{side}_name = [#{side.inspect}, :#{side}]"
  end
end

o = Option.new(:numeric)
p o.boolean?, o.numeric?, o.hash?
p o.left_name, o.right_name

# a superclass reading the subclass's list through `self.class::` leaves the
# loop's list as it was
class Argument
  VALID_TYPES = [:numeric, :hash]

  def valid?(type) = self.class::VALID_TYPES.include?(type)
end

class Switch < Argument
  VALID_TYPES = [:on, :off]

  VALID_TYPES.each do |type|
    class_eval "def #{type}? = #{type.inspect}"
  end
end

p Switch.new.valid?(:off), Switch.new.valid?(:hash), Argument.new.valid?(:hash)
p Switch.new.on?
