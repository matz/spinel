# An empty `[]` / `{}` reads as no type until its use settles one, and the
# joins of `&&=` / `||=`, a rescue modifier, a lambda's returns, a loop's
# breaks and a catch's throws took the other value's type for it: the
# container was stored in a String slot or an Integer slot, or the value
# came back as nil or 0.
c = [1].sample

y = "s"; y &&= []; p y
y = "s"; y &&= {}; p y
y = "s"; y &&= [1]; p y
y = [nil]; y &&= {}; p y
y = 1; y &&= []; p y
y = [1]; y &&= []; p y
y = false; y ||= {}; p y
y = nil; y ||= []; p y
def and_assign(s) = (s &&= []; s)
p and_assign("q")

x = ((1..3) rescue []); p x
x = (Integer("x") rescue []); p x
x = (3r rescue {}); p x
x = (Integer("3") rescue []); p x
x = ("s" rescue {}); p x

l = lambda { |v| return {} if v; 1 }
p l.(true), l.(false)
l = lambda { |v| return [] if v; "s" }
p l.(true), l.(false)
l = ->(v) { return [] if v; [1, 2] }
p l.(true), l.(false)
l = lambda { |v| return Hash.new if v; :x }
p l.(true), l.(false)
l = lambda { |v| [1].each { return [] if v }; 2.5 }
p l.(true), l.(false)

x = loop do break [] end; p x
*y = loop do break [] end; p y
x = loop { break {} }; p x
x = loop { break Hash.new }; p x
i = 0
x = loop do i += 1; break [] if i > 2; break 1 if i > 5 end; p x

x = catch(:t) { throw :t, [] if c == 1; "s" }; p x
x = catch(:t) { throw :t, {} }; p x
x = catch { |t| throw t, [] }; p x
