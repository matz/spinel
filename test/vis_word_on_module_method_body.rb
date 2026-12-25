module M
  def pv; 1; end
  def self.lock; private :pv; end
end
class K; include M; end
M.lock
begin; puts K.new.pv; rescue NoMethodError => e; puts e.class; end
