class Object; def self.cm = "cm"; end
class K
  def self.method_missing(n, *a) = "mm:#{n}"
end
puts K.cm
