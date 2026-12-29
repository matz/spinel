require "resolv"

name = Resolv::DNS::Name.create("www.Example.test")
full = Resolv::DNS::Name.create("www.example.test.")
p name.to_s, name.absolute?, name.length, name[1].to_s, name.to_a.map(&:to_s)
p full.to_s, full.absolute?, full.inspect
p Resolv::DNS::Name.create(name).equal?(name)
p full == Resolv::DNS::Name.create("WWW.example.TEST."), full == name
p name.hash == Resolv::DNS::Name.create("www.example.test").hash
p full.subdomain_of?(Resolv::DNS::Name.create("example.test."))
p full.subdomain_of?(Resolv::DNS::Name.create("example.test"))
p full.subdomain_of?(full), full.subdomain_of?(Resolv::DNS::Name.create("."))
p Resolv::DNS::Name.create("").absolute?
p Resolv::DNS::Name.create("Ä") == Resolv::DNS::Name.create("ä")

label = "a" * 63
p Resolv::DNS::Name.create([label, label, label, "b" * 61].join(".")).length
p Resolv::DNS::Name.create("a..b").to_s, Resolv::DNS::Name.create("..a.b..").inspect
["a" * 64, ([label] * 4).join("."), 1].each do |arg|
  Resolv::DNS::Name.create(arg)
rescue Resolv::ResolvError, ArgumentError => e
  p e.class
end

p Resolv::DNS::Name.new(name.to_a, false) == name
names = { full => 1 }
p names[Resolv::DNS::Name.create("WWW.Example.test.")]
