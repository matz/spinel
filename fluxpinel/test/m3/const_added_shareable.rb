# shareable_constant_value: literal

# The value is frozen before const_added sees it, but not after an operator
# write.

module Hooked
  def self.const_added(name)
    v = const_get(name)
    p [name, v.frozen?, v]
    v << 2 unless v.frozen?
  end

  A = [1]
  Hooked::B = [1]
  C ||= [1]
  Hooked::D ||= [1]
  E = []
  E &&= [3]
  Hooked::E &&= [4]
  F = "s"
  G = []
  G += [1]
  Hooked::G += [3]
end
p Hooked::A, Hooked::E, Hooked::G

# a write that does not happen leaves the value as it is
Hooked.const_set(:H, [1])
module Hooked
  H ||= [5]
  Hooked::H ||= [6]
end
p Hooked::H.frozen?
