# A `new` whose initialize takes no argument (BasicObject's, or a
# keyword_init Struct given positionals) runs every argument in the order
# written before it raises its ArgumentError: a keyword Hash built ahead
# of the call ran before the positionals.
class K; end
S = Struct.new(:k, keyword_init: true)
$o = []
def a(x) = ($o << x; x)
def try = (yield rescue $!.message)
p try { K.new(a(1), *[a(2)], k: a(3)) }, $o
$o = []
p try { K.new(a(1), k: a(3)) }, $o
$o = []
p try { K.new(a(1), *[1], k: a(3), **{ j: a(4) }) }, $o
$o = []
p try { S.new(a(1), k: a(3)) }, $o
$o = []
p try { S.new(a(1), *[a(2)], k: a(3)) }, $o
