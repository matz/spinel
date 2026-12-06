# A method handing its &block on to an iterator of a receiver that may hold
# another kind (nil here) answers what CRuby's iterator does.
def walk(t, &b) = t.reverse_each(&b)
walk(nil) if ARGV.size > 99
p(walk([1, 2]) { |x| x })
p(walk({a: 1}) { |k, v| k })
p(walk(1..2) { |x| x })

def pairs(t, &b) = t.each_pair(&b)
pairs(nil) if ARGV.size > 99
p(pairs({a: 1}) { |k, v| k })

def walk_rest(t, *a, &b) = t.reverse_each(*a, &b)
walk_rest("x") if ARGV.size > 99
p(walk_rest({a: 1, b: 2}) { |x| x })
p(walk_rest([3, 4]) { |x| x })

def sel(t, &b) = t.select!(&b)
sel(nil) if ARGV.size > 99
p(sel([1, 2]) { |x| x > 1 })
def keep(t, &b) = t.keep_if(&b)
keep(nil) if ARGV.size > 99
p(keep([1, 2]) { |x| x > 1 })
def rej(t, &b) = t.reject!(&b)
rej(nil) if ARGV.size > 99
p(rej([1, 2]) { |x| x > 1 })
def fil(t, &b) = t.filter!(&b)
fil(nil) if ARGV.size > 99
p(fil([1, 2]) { |x| x > 1 })
