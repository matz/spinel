o = Object.new
def o.method_missing(n, *a) = n == :ok ? [n, a] : super
begin; o.nope; rescue NoMethodError => e; puts e.message.sub(/#<Object:0x\h+>/, "OBJ"); end
