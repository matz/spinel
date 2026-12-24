class A < StandardError
  def self.exception(*a) = new("A-ex:#{a.first}")
end
class Object; def equal?(o) = 1; end
k = A
begin; raise k, "eq"; rescue Exception => e; puts "#{e.class}: #{e.message}"; end
