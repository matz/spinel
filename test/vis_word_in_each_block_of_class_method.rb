class K
  def a; 1; end
  def self.lockall(*ns) = ns.each { |n| private n }
  lockall :a
end
begin; puts K.new.a; rescue NoMethodError => e; puts e.class; end
