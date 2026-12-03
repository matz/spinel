# A Kernel module function called on a value that may be the Kernel
# module or something else: Kernel's own (public) module function where
# the value is Kernel, the private-method raise on any other value for a
# call that keeps visibility, Kernel's function for a send.
k = Kernel
k = nil if ARGV.size > 99
p k.public_send(:Array, nil)
p k.send(:Array, nil)
p k.Array(1)
p k.public_send(:Integer, "18")
p k.public_send(:Float, "1.5")
p k.public_send(:String, 3)
p k.public_send(:Hash, nil)
p k.Integer("20", 16)
p k.public_send(:Rational, 1, 3)
p k.format("%03d", 7)

[Kernel, nil, 5, "s"].each do |v|
  begin
    p v.public_send(:Array, [1, 2])
  rescue NoMethodError => e
    p e.message
  end
  p v.send(:Integer, "9")
end

j = ARGV.size > 99 ? 1 : Kernel
p j.Float("2.25")
p j.String(:sym)
