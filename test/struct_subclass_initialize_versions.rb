# A Struct or Data subclass whose initialize is defined again runs, at a
# construction that may run on either side of the redefinition, the
# version in effect where it runs: the constructor calls the entry over
# the versions, its count's, as a class's constructor does. Before any
# version runs, the members constructor answers. (One later definition
# alone is the table's, as on every build.)
S = Struct.new(:a, :b)
class T < S; end
f = -> { [(T.new(1).to_a rescue $!.message), (T.new(1, 2).to_a rescue $!.message)] }
p f.()
class T; def initialize(a, b = 9) = super(a * 2, b); end
p f.()
class T; def initialize(a) = super(a * 3, nil); end
p f.()
K = Struct.new(:a, :b, keyword_init: true)
class L < K; end
g = -> { L.new(a: 1).to_a }
p g.()
class L; def initialize(a:, b: 9) = super(a: a * 2, b: b); end
p g.()
class L; def initialize(a:) = super(a: a * 3, b: nil); end
p g.()
D = Data.define(:a, :b)
class E < D; end
h = -> { E.new(a: 1, b: 2).to_h }
p h.()
class E; def initialize(a:, b: 9) = super(a: a * 2, b: b); end
p h.()
class E; def initialize(a:, b:) = super(a: a * 3, b: b); end
p h.()
