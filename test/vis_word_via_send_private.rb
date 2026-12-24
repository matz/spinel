class K
  def pv; 1; end
  def self.lock; send(:private, :pv); end
end
K.lock
begin; puts K.new.pv; rescue NoMethodError => e; puts e.class; end
