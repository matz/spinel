# Runtime class const_get and const_defined? with prepended modules shadowing
# a superclass constant and module-owned constants beside an unrelated class.
module P1
  class Item; end
end
class S1
  class Item; end
end
class T1 < S1
  prepend P1
end
class T1Sub < T1
end

module Q2
  class Trans; end
end
module P2
  include Q2
end
class S2
  class Trans; end
end
class T2 < S2
  prepend P2
end

module M1
  class ModItem; end
end
module M2
  include M1
  class ModItem; end
end

module D1; class DeepItem; end; end
module D2; include D1; end
module D3; include D2; end
module D4; include D3; end
module D5; include D4; end
module D6; include D5; end
module D7; include D6; end
module D8; include D7; end
module D9; include D8; end
module D10; include D9; end
module D11; include D10; end
module D12; include D11; end
module D13; include D12; end
module D14; include D13; end
module D15; include D14; end
module D16; include D15; end
class DeepSup; class DeepItem; end; end
class DeepSub < DeepSup; prepend D16; end

module M3
  class CItem; end
  CVAL = :m3
end
class Other3
  class CItem; end
  CVAL = :other3
end
class Uses3
  include M3
end
class Sub3 < Uses3
end
class PUses3
  prepend M3
end
class PSub3 < PUses3
end
class Unrel3
end

def read(k, n) = k.const_get(n)
def held(k, n) = k.const_defined?(n)

[T1, T1Sub, S1, P1, Unrel3].each do |k|
  p [:Item, k, held(k, :Item), (read(k, :Item) rescue $!.message)]
end
[T2, S2, P2, Q2, Unrel3].each do |k|
  p [:Trans, k, held(k, :Trans), (read(k, :Trans) rescue $!.message)]
end
[M1, M2, Unrel3].each do |k|
  p [:ModItem, k, held(k, :ModItem), (read(k, :ModItem) rescue $!.message)]
end
[DeepSub, DeepSup, D1, Unrel3].each do |k|
  p [:DeepItem, k, held(k, :DeepItem), (read(k, :DeepItem) rescue $!.message)]
end
p [:DeepItem_mod, read(D16, :DeepItem)]
[:CItem, :CVAL].each do |n|
  [M3, Other3, Uses3, Sub3, PUses3, PSub3, Unrel3].each do |k|
    p [n, k, held(k, n), (read(k, n) rescue $!.message)]
  end
end
