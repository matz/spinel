# A method_missing gets the name the program called, where that name is an alias of a builtin Enumerable method.
module Enumerable
  alias collect2 map
end
class Any
  def method_missing(name, *args) = [:missing, name]
  def respond_to_missing?(*) = true
end
p Any.new.collect2
p [Any.new, [1]][ARGV.size].collect2 { |x| x + 1 }
p [1].collect2 { |x| x + 1 }
