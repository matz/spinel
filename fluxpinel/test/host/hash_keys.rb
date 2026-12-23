# Objects of the kernel (test/kernel/app.rb) as the keys of a Hash: the
# kernel finds an entry by an equal key when a script calls it, and a Hash
# of a script does with the same objects.

p FxKernel.record_keys

h = { FxKernel.record_pair => :pair, FxKernel.record_tag => :tag }
p h[FxKernel.record_pair], h[FxKernel.record_tag]
p h.key?(FxKernel.record_tag), h.size
p [FxKernel.record_pair, FxKernel.record_pair].uniq.size

# a class of the script keeps its own
Own = Struct.new(:a)
p({ Own.new(1) => 1 }[Own.new(1)])

# a key inside an Array, which hashes its elements
p({ [FxKernel.record_pair] => 1 }[[FxKernel.record_pair]])
