l = -> { module Mx; def self.z = 1; end }
p defined?(Mx)
begin; Mx; rescue NameError => e; p e.class; end
l.()
p Mx.z
