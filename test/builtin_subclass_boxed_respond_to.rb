# A boxed instance of a String, Range or Time subclass answers respond_to?
# for its builtin's methods, as an Array or Hash subclass one does.
class T2 < String; end
class T3 < String
  def initialize(s, k = 1) = super(s)
end
class T4 < Array; end
u = [T2.new("a"), 1.0][0]
p u.respond_to?(:upcase)
v = [T3.new("a"), 1.0][0]
p v.respond_to?(:upcase), v.respond_to?(:nope)
w = [T4.new, 1.0][0]
p w.respond_to?(:push)
class R5 < Range; end
class T6 < Time; end
x = [R5.new(1, 2), 1.0][0]
p x.respond_to?(:each), x.respond_to?(:upcase)
y = [T6.at(0), 1.0][0]
p y.respond_to?(:year), y.respond_to?(:push)
