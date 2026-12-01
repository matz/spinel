# Assigning a local holding an empty Hash or Hash.new(default) to a global,
# constant, or class variable must preserve both its default value and aliasing.

# 1. Global variable aliased from a local Hash.new(0)
h1 = Hash.new(0)
$g1 = h1
p [:g1_miss, $g1[:x], $g1.default]

# 2. Writes through the global remain visible through the local and keep the default
h2 = Hash.new(0)
$g2 = h2
$g2[:a] = 1
$g2[:b] = "hello"
p [:g2_alias, h2[:a], h2[:b], h2[:missing], $g2[:a], $g2[:b], $g2[:missing]]

# 3. Multi-hop local chain into a global
h3 = Hash.new(:dflt)
h3_b = h3
$g3 = h3_b
p [:g3_chain, $g3[:nope], $g3.default]

# 4. Constant aliased from a local Hash.new(0)
h4 = Hash.new(42)
CONST_H = h4
p [:const_h, CONST_H[:missing], CONST_H.default]

# 5. Empty literal `{}` aliased through a global
h5 = {}
$g5 = h5
$g5[:k] = 99
p [:empty_lit, h5[:k], $g5[:k], h5[:missing]]

# 6. Pre-populated local Hash.new(0) widened through global
h6 = Hash.new(0)
h6[:a] = 1
$g6 = h6
$g6[:b] = "str"
p [:g6_widen, h6[:a], h6[:b], h6[:missing], $g6[:a], $g6[:b], $g6[:missing]]

# 7. Class variable aliased from a local Hash.new(0)
class CvarHost
  h = Hash.new(7)
  @@ch = h
  def self.check
    @@ch[:a] = "ok"
    [@@ch[:a], @@ch[:missing], @@ch.default]
  end
end
p [:cvar_h, CvarHost.check]
