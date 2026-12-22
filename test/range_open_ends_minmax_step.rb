# Range#max and #min with a block on a beginless or endless Integer
# Range materialized the Range first, so the walk's error spoke instead
# of CRuby's RangeError; a beginless Range's blockless step with a
# non-numeric step or end answered an Enumerator where CRuby raises
# ArgumentError.
def t; yield; rescue => e; "#{e.class}: #{e.message}"; end
p t { (..1).max { |a, b| a <=> b } }, t { (1..).max { |a, b| a <=> b } }, t { (..1).min { |a, b| a <=> b } }, t { (1..).min { |a, b| a <=> b } }
p t { (1..3).max { |a, b| a <=> b } }, t { (1..3).min { |a, b| b <=> a } }, t { (..1).max }, t { (1..).min }
p t { Range.new(nil, nil).step(1) }, t { (..10).step("a") }, t { (..10).step(1) }, t { (1..).step(2).first(2) }
