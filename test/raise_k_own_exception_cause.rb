class A < StandardError
  def self.exception(*a) = new("A-ex:#{a.first}")
end
k = A
begin; raise k, "m", cause: nil; rescue Exception => e; puts "#{e.class}: #{e.message}"; end
