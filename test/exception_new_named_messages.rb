# spinel: gc-stress
e = NameError.new(123, :foo)
p [e.message, e.name]
p NameError.new("", :missing).message
p NameError.new(nil, :missing).message
s = +"a"
e = NoMethodError.new(s, :lookup, [1], true)
s << "b"
p [e.message, e.name, e.args, e.private_call?]
e = NoMethodError.new(42, :lookup, [2], false, receiver: 3)
p [e.message, e.name, e.args, e.private_call?, e.receiver]
e = NameError.new((puts :message; "text"), (puts :name; :item))
p [e.message, e.name]
