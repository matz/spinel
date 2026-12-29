# A reopened Exception#to_s that calls super, beside a reopened
# Object#to_s: super reaches Object's method.
class Object
  def to_s = self.class.name
end
class Exception
  def to_s = super
end
class E < StandardError; end
puts E.new
