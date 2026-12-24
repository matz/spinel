# a method_missing that assigns its name, and sends by it
class Spoken
  def initialize(s) = @s = s
  def to_s = "to_s"
  def respond_to_missing?(n, all = false) = n == :to_str || super
  def method_missing(n, *a) = n == :to_str ? @s : super
end
class Renames
  def respond_to_missing?(n, all = false) = true
  def method_missing(name, *a)
    name = "jo" + "in"
    [Spoken.new("hi")].send(name)
  end
end
puts Renames.new.anything
