class A < StandardError
  def self.exception(*a) = new("A-ex:#{a.first}")
end
begin; raise A, "m", ["bt1"]; rescue Exception => e; puts "#{e.class}: #{e.message} #{e.backtrace.inspect}"; end
k = A
begin; raise k, "m", ["bt1"]; rescue Exception => e; puts "#{e.class}: #{e.message} #{e.backtrace.inspect}"; end
