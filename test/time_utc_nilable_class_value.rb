# Time's makers on a Class value that may also be nil or another value,
# where Time#utc of the same name takes no argument.
k = Time
k = nil if ARGV.size > 99
p k.utc(2000).year
p k.utc(2000, 2).month
k2 = Time
k2 = 1 if ARGV.size > 99
p k2.utc(2001).year
k3 = [Time, 1][0]
p k3.utc(2002).year
t = Time.at(0).utc
t = nil if ARGV.size > 99
p t.utc.year
