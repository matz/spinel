# A block given to a call dispatched between a method that yields and one that
# does not takes what the yielding one's run-time form hands it.
class Words; def go(n) = yield([n]); end
class Plain; def go(n) = [n]; end
def strs(r) = [Words.new, Plain.new].first.go("s") { |a| r << a }

class Sums; def sum_up(n) = yield([n, n]); end
class Rest; def sum_up(n) = n; end
def flts(r) = [Rest.new, Sums.new].last.sum_up(1.5) { |a| r << a.sum }

class Keyed; def keyed(n) = yield({k: n}); end
class Bare; def keyed(n) = n; end
def hashes(r) = [Keyed.new, Bare.new].first.keyed(:v) { |h| r << h }

r = []
strs(r)
flts(r)
hashes(r)
p r
p [Words.new, Plain.new].last.go("t") { |a| a }
