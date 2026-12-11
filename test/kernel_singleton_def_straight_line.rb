# Straight-line calls on Kernel, ordered by the program text around a singleton def.
p Kernel.rand(1)
r = [0].map { Kernel.rand(1) }
p r
p [Kernel.format("%d", 1), (module Kernel; def self.format(*a) = "own"; end; :format), Kernel.format("%d", 2)]
begin
  Kernel.raise("x")
  puts "not reached"
rescue => e
  p e.message
end
module Kernel
  def self.rand(*a) = 42
  def self.raise(*a) = :ks_r
end
p Kernel.rand(1)
p [0].map { Kernel.rand(1) }
p Kernel.raise("y")
