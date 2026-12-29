class Object; def blorp(*) = "obj"; end
module Q; private def blorp(*) = 1; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
$i = 0
while $i < 2
  p K.blorp
  class Object; extend Q if $i == 1; end
  $i += 1
end
