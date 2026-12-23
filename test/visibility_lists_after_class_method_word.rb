class K
  def pv; 1; end
  def self.lock; private :pv; end
end
K.lock
p K.private_method_defined?(:pv)
p K.private_instance_methods(false)
p K.public_instance_methods(false)
