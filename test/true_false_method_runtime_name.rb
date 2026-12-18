n = :nope
p((true.method(n) rescue $!.class))
p((false.method(n) rescue $!.class))
p((true.public_method(n) rescue $!.class))
p((nil.method(n) rescue $!.class))
p((true.method(:nope) rescue $!.class))
begin
  false.method(n)
rescue NameError => e
  p e.message
end
m = :to_s
p true.method(m).call
p false.method(m).call
m = :&
p true.method(m).call(false)
p false.method(m).call(true)
