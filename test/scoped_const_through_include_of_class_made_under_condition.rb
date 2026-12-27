# A class made under a condition, whose one header includes a module: a
# read of the class's constant after it finds the module's ahead of the
# superclass's, as where the header ran its include ran too.
module A; X = :a; end
class Base; X = :base; end
class K < Base; include A; end if ARGV.size < 99
p K::X
unless ARGV.size > 99 then class K2 < Base; include A; end end
i = 0
while i < 1 do i += 1; p K2::X end
if ARGV.empty?
  class K3 < Base
    def m = 1
    include A
    Y = X
  end
end
p K3::X, K3::Y
