class C
  def self.name = "NM"
end
o = C.new
p C.name
p o.class.name
p o.class.to_s
p [C].map(&:name)
k = C
p k.name
p o.class == C
