# An exception class read out of an Array or answered by a method builds
# its instance as the class written out does: NameError's name, NoMethodError's
# args, the receiver: and key: keywords, and no receiver or key unless given.
k = [NameError, 1][0]
p((k.new("M").receiver rescue $!.class))
p((k.new("M", :foo).name rescue $!.message))
p k.new("M", :foo).message
p k.new("M", receiver: 7).receiver
p((k.new("M", :a, :b) rescue $!.class))

j = [NoMethodError, 1][0]
p((j.new(receiver: 5).receiver rescue $!.message))
e = j.new("M", :bar, [1, 2], true)
p e.name, e.args, e.private_call?, e.message
p((j.new("M").receiver rescue $!.message))

def id(v) = v
id(1) if ARGV.size > 99
p((id(NoMethodError).new("Message").receiver rescue $!.class))
p id(NameError).new.message

ke = [KeyError, 1][0]
x = ke.new("K", receiver: {a: 1}, key: :a)
p x.receiver, x.key, x.message
p((ke.new("K").key rescue $!.message))
p((ke.new("K").receiver rescue $!.message))

fe = [FrozenError, 1][0]
p fe.new("F", receiver: "s").receiver
p((fe.new("F").receiver rescue $!.message))

# a message alone, and the other exceptions, as before
se = [StandardError, 1][0]
p se.new("S").message
p((se.new("S", 1) rescue $!.message))

class MyNameError < NameError; end
m = [MyNameError, 1][0]
y = m.new("N", :nm)
p y.class, y.name, y.message
p((m.new("N").receiver rescue $!.message))
p((raise k.new("raised", :zz) rescue [$!.class, $!.name]))
