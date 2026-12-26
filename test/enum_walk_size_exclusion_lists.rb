# two walks whose classes with no size differ, in two lists of the same count
# and the same hash
class K0; include Enumerable; def each; yield 1; yield 2; end; def size = 2; end
class K1; include Enumerable; def each; yield 1; yield 2; end; alias size count; end
class K2; include Enumerable; def each; yield 1; yield 2; end; end
class K3; include Enumerable; def each; yield 1; yield 2; end; end
class K4; include Enumerable; def each; yield 1; yield 2; end; end
class K5; include Enumerable; def each; yield 1; yield 2; end; end
class K6; include Enumerable; def each; yield 1; yield 2; end; end
class K7; include Enumerable; def each; yield 1; yield 2; end; end
class K8; include Enumerable; def each; yield 1; yield 2; end; end
class K9; include Enumerable; def each; yield 1; yield 2; end; end
class K10; include Enumerable; def each; yield 1; yield 2; end; end
class K11; include Enumerable; def each; yield 1; yield 2; end; end
class K12; include Enumerable; def each; yield 1; yield 2; end; end
class K13; include Enumerable; def each; yield 1; yield 2; end; end
class K14; include Enumerable; def each; yield 1; yield 2; end; end
class K15; include Enumerable; def each; yield 1; yield 2; end; end
class K16; include Enumerable; def each; yield 1; yield 2; end; end
class K17; include Enumerable; def each; yield 1; yield 2; end; end
class K18; include Enumerable; def each; yield 1; yield 2; end; end
class K19; include Enumerable; def each; yield 1; yield 2; end; end
class K20; include Enumerable; def each; yield 1; yield 2; end; end
class K21; include Enumerable; def each; yield 1; yield 2; end; end
class K22; include Enumerable; def each; yield 1; yield 2; end; end
class K23; include Enumerable; def each; yield 1; yield 2; end; end
class K24; include Enumerable; def each; yield 1; yield 2; end; end
class K25; include Enumerable; def each; yield 1; yield 2; end; end
class K26; include Enumerable; def each; yield 1; yield 2; end; end
class K27; include Enumerable; def each; yield 1; yield 2; end; end
class K28; include Enumerable; def each; yield 1; yield 2; end; end
class K29; include Enumerable; def each; yield 1; yield 2; end; end
class K30; include Enumerable; def each; yield 1; yield 2; end; end
class K31; include Enumerable; def each; yield 1; yield 2; end; end
class K32; include Enumerable; def each; yield 1; yield 2; end; end
class K33; include Enumerable; def each; yield 1; yield 2; end; end
class K34; include Enumerable; def each; yield 1; yield 2; end; end
class K35; include Enumerable; def each; yield 1; yield 2; end; end
class K36; include Enumerable; def each; yield 1; yield 2; end; end
class K37; include Enumerable; def each; yield 1; yield 2; end; end
class K38; include Enumerable; def each; yield 1; yield 2; end; end
class K39; include Enumerable; def each; yield 1; yield 2; end; end
class K40; include Enumerable; def each; yield 1; yield 2; end; alias size count; end
class K41; include Enumerable; def each; yield 1; yield 2; end; def size = 2; end
o = [K0.new, K1.new, K40.new, K41.new, K2.new, K7.new]
p o[0].map.size
p o[1].map.size
p o[2].map.size
p o[3].map.size
p o[4].map.size
p o[5].map.size
class K1; remove_method :size; end
class K40; remove_method :size; end
class K2; alias size count; end
class K7; alias size count; end
p o[0].map.size
p o[1].map.size
p o[2].map.size
p o[3].map.size
p o[4].map.size
p o[5].map.size
