# A module method that undefines a method named by a value, extended into
# a class and called in its body, takes the method away from the class it
# is called in (activesupport's remove_possible_method), and a subclass's
# call takes the subclass's own away, not its superclass's.
module Dropper
  def drop_if_defined(method)
    undef_method(method) if method_defined?(method)
  end
end

class Conf
  extend Dropper
  def gone = 1
  def kept = 2
  drop_if_defined :gone
  drop_if_defined :never
end
class Sub < Conf
  def gone = 3
end
class Other < Conf
  def kept = 4
  drop_if_defined :kept
end
[Conf, Sub, Other].each do |k|
  p [:gone, :kept].map { |m| k.method_defined?(m) }
end
