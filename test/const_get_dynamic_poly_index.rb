# An index store through a run-time name's const_get whose key is an
# Integer or a String at run time: the String Array constant takes the
# value, as CRuby's does. (The program has no Integer-keyed store, which
# would widen the constants on its own.)
def pick_key(n) = n > 5 ? "bad" : 0

KEYS = ["k"]
key = pick_key(ARGV.length)
Object.const_get(["KEYS"][ARGV.length])[key] = :x
p KEYS

VALS = ["v", "w"]
Object.const_get(["VALS"][ARGV.length])[pick_key(ARGV.length)] = 7
p VALS
VALS.each_with_index { |s, i| puts "#{i} #{s}" }
