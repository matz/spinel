module A
  def a = :a
  def self.included(base) = puts("A included #{base}")
end
module B
  def b = :b
end
module E
  def self.extended(base) = puts("E extended #{base}")
end
module P
  def self.prepended(base) = puts("P prepended #{base}")
end
module NS
  module Inner
    def self.included(base) = puts("NS::Inner included #{base}")
  end
end
