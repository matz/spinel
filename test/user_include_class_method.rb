module M; def mm = "mm"; end
class Box
  def self.include(m); puts "box include #{m}"; end
end
Box.include(M)
p Box.new.respond_to?(:mm)
