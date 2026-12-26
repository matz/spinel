# A self.=== defined on Class itself is not the matcher of other classes:
# any? and all? given Integer still test is_a?.

class Class; def self.===(x, *rest) = false; end
p [1].any?(Integer), [1, 2].all?(Integer), ["s"].none?(Integer)
