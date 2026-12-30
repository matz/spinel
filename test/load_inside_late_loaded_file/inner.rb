module Inner
  AT_LOAD = [pick(0) == pick(0), pick(0).tag]
  def self.same(a, b) = a == b
  def self.tag(a) = a.tag
end
p Inner::AT_LOAD
