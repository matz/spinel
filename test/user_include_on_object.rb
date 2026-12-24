module M; def mm = "mm"; end
class Object
  def self.include(m); puts "object include"; end
end
Object.include(M)
p 1.respond_to?(:mm)
