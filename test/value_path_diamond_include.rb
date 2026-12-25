module M1; Y = 10; end
module M2; Y = 20; end
module M3; include M1; end
class K; include M1; include M2; include M3; end
[K].each { |k| p k::Y }
p K.ancestors.first(4)
p K::Y
