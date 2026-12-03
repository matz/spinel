# A class or module value held in a local that a dead branch also sets to
# nil answers frozen? and freeze as the plain class value does.

class Plain; end
class Later; end
class Typed; end
module Mod; end

k = Plain
k = nil if ARGV.size > 99
p Plain.frozen?
p k.frozen?

m = Mod
m = nil if ARGV.size > 99
p m.frozen?

# freeze through the nilable value: the class itself is frozen afterwards
l = Later
l = nil if ARGV.size > 99
p l.freeze
p l.frozen?
p Later.frozen?

# freeze through the plain value: the nilable one sees it
t = Typed
t = nil if ARGV.size > 99
Typed.freeze
p t.frozen?

# nil itself still answers as nil does
n = nil
n = Plain if ARGV.size > 99
p n.frozen?
