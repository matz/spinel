k = [Kernel, 1][0]
p k.respond_to?(:Integer)
p Kernel.respond_to?(:Integer)
p k.respond_to?(:puts)
p Kernel.respond_to?(:puts)
p k.respond_to?(:sprintf)
