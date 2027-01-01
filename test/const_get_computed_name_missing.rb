class K; def self.const_missing(n) = [:miss, n]; end
p K.const_get([:NO].first)
n = 2
p K.const_get("V#{n}")

class Lookup
  FOUND = 42
  def self.const_missing(name) = [:missing, name]
end
def name_for(key)
  puts key
  key
end
p Lookup.const_get(name_for(:ABSENT))
p Lookup.const_get(name_for("FOUND"))
p Lookup.const_get(name_for("OTHER"))
begin
  Lookup.const_get(name_for("lower"))
rescue NameError => e
  p e.class
end
