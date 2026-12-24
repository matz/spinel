class E1 < StandardError
  def self.exception(*a) = RuntimeError.new("wrapped #{a.inspect}")
end
k = E1
begin; raise k, "boom"; rescue Exception => e; p [e.class, e.message]; end
begin; raise E1, "boom"; rescue Exception => e; p [e.class, e.message]; end
[E1].each { |c| begin; raise c, "z"; rescue Exception => e; p [e.class, e.message]; end }
