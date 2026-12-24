module M1; Y = 10; end
module M2; Y = 20; end
module M3; include M1; end
class K; include M1; include M2; include M3; def y = Y; end
p K::Y
p K.new.y
p K.const_defined?(:Y)
[K].each { |k| p k::Y }
p K.const_get(:Y)
