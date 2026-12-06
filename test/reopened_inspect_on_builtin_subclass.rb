# A reopened Array's or Hash's inspect or to_s runs for an instance of the
# program's subclass of it: the method takes self boxed, where the display
# paths handed it the instance as a struct no C type names.
class Array
  def inspect
    "A(#{size})"
  end
  def to_s
    "T(#{size})"
  end
end
class Hash
  def inspect
    "H(#{size})"
  end
end
class Sub < Array
  def initialize(n)
    super()
    @n = n
  end
  attr_reader :n
end
class Names < Array
end
class Tab < Hash
end
s = Sub.new(7)
s << 1 << 2
puts s.inspect
puts s.to_s
p s
puts "#{s}"
puts s.n
n = Names.new
n << "a"
p n
puts n.to_s
t = Tab.new
t[:a] = 1
p t
puts t.inspect
x = [s, n, t, [1], { b: 2 }, 3][ARGV.size + 1]
p x
puts x.inspect
y = [s, n, t, [1], { b: 2 }, 3]
y.each { |e| puts e.inspect }
