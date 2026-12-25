class Module; def zork = "module-zork"; end
class K
  def self.method_missing(n, *a) = "mm:#{n}"
end
puts K.zork
