# A literal word in a class_eval block, where the program also removes methods by a run-time name: every word of the
# block changes what a pattern sees.
class C
  def deconstruct = [1]
  def other = 1
  def third = 1
  def self.rm(n) = undef_method(n)
end
x = C.new
s = ->{ p((x in [1])) }
s.()
C.class_eval { private :deconstruct }
s.()
C.rm(ARGV.empty? ? :other : :zip)
p x.respond_to?(:other)
C.class_eval { private :third; public :deconstruct; private :third }
s.()
C.class_eval { private :deconstruct; public :deconstruct }
s.()
C.class_eval { private :third, :deconstruct }
s.()
