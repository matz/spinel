class K
  def pv; 1; end
  def self.lock(*n); private(*n); end
end
K.lock(:pv)
begin; puts K.new.pv; rescue NoMethodError => e; puts e.class; end
