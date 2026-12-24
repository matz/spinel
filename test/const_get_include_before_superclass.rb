module A; X = :a; end
class Base; X = :base; end
class K < Base; include A; end
p K.const_get(:X)
p K::X
class Own; Z = :own; end
class Other; Y = :y; end
[Own, Other].each { |k| p((k.const_get(:Z) rescue :err)) }
[Own, Other].each { |k| p((k.const_get(:Y) rescue :err)) }
