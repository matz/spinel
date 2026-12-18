# NoMethodError#args and #receiver of a call with no argument on a value
# that holds nil, or a number, in a local or an instance variable: an empty
# list, as the call had no arguments.
x = nil
p((x.size rescue $!.args))
p((x.length rescue $!.args))
p((x.foo(1, 2) rescue $!.args))
p((nil.size rescue $!.args))
class C
  def initialize = @a = nil
  def a_size = @a.size
end
p((C.new.a_size rescue $!.args))
p((C.new.a_size rescue $!.receiver))
y = [1.5, "s"][0]
p((y.size rescue $!.args))
p((y.size rescue $!.receiver))
z = [2, "s"][0]
p((z.bytesize rescue [$!.class, $!.args]))
