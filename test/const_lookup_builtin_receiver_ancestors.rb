# Object.const_defined? and Object.const_get, and the same on another
# builtin receiver, see the constants of the receiver's ancestors only: not
# those of a module it does not include, nor of a module of the program.
module Comparable; CC = 3; end
module Enumerable; EE = 1; end
module Kernel; KK = 2; end
module M; class Inner; end; NN = 5; end

p Object.const_defined?(:CC), Object.const_defined?(:EE), Object.const_defined?(:KK)
p Object.const_defined?(:NN), Object.const_defined?(:Inner)
p Integer.const_defined?(:CC), Integer.const_defined?(:EE), Integer.const_defined?(:KK)
p Array.const_defined?(:CC), Array.const_defined?(:EE)
p Comparable.const_defined?(:KK), Comparable.const_defined?(:EE)
p BasicObject.const_defined?(:KK)

p Object.const_get(:KK)
p((Object.const_get(:EE) rescue $!.message))
p((Object.const_get(:CC) rescue $!.message))
p((Object.const_get(:NN) rescue $!.message))
p((Object.const_get(:Inner) rescue $!.message))
p Object.const_get("M::NN"), Object.const_get(:M)
p Integer.const_get(:CC), Integer.const_get(:KK)
p((Integer.const_get(:EE) rescue $!.message))
p Array.const_get(:EE)
p((Array.const_get(:CC) rescue $!.message))
p Comparable.const_get(:CC), Enumerable.const_get(:KK)

# a class declared under a builtin by its qualified name (IO::Buffer)
p IO::Buffer
p IO.const_defined?(:Buffer), File.const_defined?(:Buffer), Object.const_defined?(:Buffer), Integer.const_defined?(:Buffer)
p IO.const_get(:Buffer)
p((Object.const_get(:Buffer) rescue $!.message))
