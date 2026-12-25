# A send of a computed name to a yield whose blocks answer values of several classes, and the copies of such a value.
def t_min = yield.send([:min, :itself][ARGV.size])
p t_min { { a: 1, b: 2 } }
p t_min { [3, 1, 2] }
p t_min { %w[b a] }

def t_minmax = yield.send([:minmax, :itself][ARGV.size])
p t_minmax { { a: 1, b: 2 } }
p t_minmax { [3, 1, 2] }

def t_freeze = yield.public_send([:freeze, :itself][ARGV.size])
p t_freeze { { a: 1 } }.frozen?
p t_freeze { [3] }.frozen?

def copy = yield.dup
def cloned = yield.clone
def frozen = yield.freeze
def both = yield.dup.freeze
x = { a: 1 }
y = copy { x }
y[:b] = 2
p x, y, copy { [3] }, copy { "s" }
p cloned { [1, "a"] }, cloned { { "k" => 2 } }, cloned { "s" }, cloned { { 1 => 2.5 } }
p frozen { x }.frozen?, x.frozen?, frozen { [2.5] }
p both { { 1 => 1 } }, both { [:a] }
