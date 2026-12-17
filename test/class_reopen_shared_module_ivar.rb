# Class and Module see the same ivar and assignment flag on each builtin.
class Module
  def record(x)
    @memo = x
  end
  def recorded? = defined?(@memo) ? true : false
end
class Class
  def recalled = @memo
  def store(x)
    @memo = x
  end
end
String.record(4)
Array.store(9)
p String.recalled, Array.recalled, Array.recorded?, Hash.recorded?
p String.instance_variable_get(:@memo)
Array.instance_variable_set(:@memo, 7)
p Array.recalled, String.recalled
