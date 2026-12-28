# is_a? and kind_of? of a constant that holds a builtin class or module, asked
# of an instance of a subclass.
A1 = Array
class C1 < Array; end
S1 = String
class C2 < String; end
H1 = Hash
class C3 < Hash; end
M1 = Comparable
class C4
  include Comparable
end
E1 = StandardError
class C5 < StandardError; end
O1 = Object
I1 = Integer
A2 = B2 = Array

x = C1.new
p x.is_a?(A2), x.is_a?(B2)
p x.is_a?(A1), x.kind_of?(A1), A1 === x, x.instance_of?(A1), x.is_a?(S1), x.is_a?(I1), x.is_a?(O1)
y = C2.new
p y.is_a?(S1), y.kind_of?(S1), y.is_a?(A1)
z = C3.new
p z.is_a?(H1), z.kind_of?(H1), z.instance_of?(H1)
p C4.new.is_a?(M1), C4.new.kind_of?(M1), x.is_a?(M1)
p C5.new.is_a?(E1), C5.new.instance_of?(E1)
def asked(v, k) = v.is_a?(k)
p asked(C1.new, A1), asked(C2.new, S1), asked(C3.new, H1)

# A name written again is not followed by its first write.
Rewritten = Array
Rewritten &&= String
Twice = Array
Twice = String
Assigned = Array
Assigned, _z = String, 1
Source = Array
Source &&= String
Through = Source
class Listed < Array; end
l = Listed.new
p l.is_a?(Rewritten), l.kind_of?(Rewritten), l.instance_of?(Rewritten)
p l.is_a?(Twice), l.is_a?(Assigned), l.is_a?(Through)

# No class on BasicObject is an Object, by either name.
Obj = Object
class Blank < BasicObject; include ::Kernel; end
class Blanker < Blank; end
b = Blank.new
p b.is_a?(Obj), b.kind_of?(Obj), b.instance_of?(Obj)
p b.is_a?(Object), b.kind_of?(Object), b.is_a?(::Object)
p Blanker.new.is_a?(Obj), Blanker.new.is_a?(Object)
p b.is_a?(BasicObject), b.is_a?(Kernel), Blanker.new.is_a?(Blank)

# a program's own const_set places no constant, whatever its name
class Registry
  def initialize = @h = {}
  def const_set(k, v) = @h[k] = v
  def fill(k) = const_set(k, 2)
end
reg = Registry.new
reg.const_set(["Coder", "Other"][ARGV.size], 1)
reg.fill(["a"][ARGV.size])
p C1.new.is_a?(A1), C1.new.kind_of?(A1)

# a receiver that holds nil answers as nil does
Root = Object
Nil_ = NilClass
Text = String
class Node; end
def pick(n) = n == 0 ? Node.new : nil
held = pick(ARGV.size + 1)
p held.is_a?(Root), held.kind_of?(Root), held.is_a?(Nil_), held.instance_of?(Nil_), held.instance_of?(Root), held.is_a?(Text)
live = pick(ARGV.size)
p live.is_a?(Root), live.kind_of?(Root), live.is_a?(Nil_), live.instance_of?(Nil_), live.instance_of?(Root), live.is_a?(Text)

# a chain of more names than a few
Z0 = Array
Z1 = Z0
Z2 = Z1
Z3 = Z2
Z4 = Z3
Z5 = Z4
Z6 = Z5
Z7 = Z6
Z8 = Z7
Z9 = Z8
p C1.new.is_a?(Z9), C1.new.kind_of?(Z8), C1.new.instance_of?(Z9)
