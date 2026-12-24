module M; def mm = "mm"; end
class String
  def self.include(m); puts "string include"; end
end
String.include(M)
p "s".respond_to?(:mm)
