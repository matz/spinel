# An alias of a builtin's method, whose old name another opening of the class defines later: the alias keeps the
# builtin's, on a receiver of a known class and on one that may be of several.
class String
  alias old_upcase upcase
  alias old_sub sub
  alias old_strip strip
end
class Integer
  alias old_succ succ
end
class Array
  alias old_size size
end
class Hash
  alias_method :old_length, :length
end
class StandardError
  alias old_message message
end
class Stack < Array
  alias stack_length length
end

mixed = [+"q", 1, [1, 2], { a: 1 }, RuntimeError.new("raised"), Stack.new([7, 8]), :sym]

class String
  def upcase = old_upcase + "!"
  def sub(a, b) = "#{a}-#{b}"
  alias strip reverse
end
class Integer
  def succ = 80
end
class Array
  def size = 81
end
if mixed.length == 7
  class Hash
    def length = 82
  end
end
class StandardError
  def message = "mine"
end
class Stack
  def length = 83
end

p mixed[0].old_upcase, mixed[0].upcase, (+"r").old_upcase, (+"r").upcase
p mixed[0].old_sub("q", "z"), mixed[0].sub(1, 2)
p mixed[0].old_strip, (+" ab").strip
p mixed[1].old_succ, mixed[1].succ, 5.old_succ
p mixed[2].old_size, mixed[2].size, [1].old_size
p mixed[3].old_length, mixed[3].length
p mixed[4].old_message, mixed[4].message
p mixed[5].stack_length, mixed[5].length, Stack.new([9]).stack_length
begin
  mixed[6].old_upcase
rescue NoMethodError => e
  puts e.class
end

# (a def ahead of the alias is the alias's)
class Float
  def abs = 90
end
class Float
  alias old_abs abs
end
p [-1.5, :a][0].old_abs
