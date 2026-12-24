class K; def im = :im; def self.t4 = instance_eval { new.im }; end
p K.t4
