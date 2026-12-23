# A civil field of Time.utc / Time.local / Time.new from a value that may
# be an Integer or a String, a String at run time: read as a String field
# is (Integer()'s ArgumentError for an invalid one, a month by its name).
h = "abc"
h = 1 if ARGV.size > 99
p((Time.utc(2000, 1, 1, h) rescue $!))
p((Time.local(2000, 1, 1, h).hour rescue $!))
m = "feb"
m = 1 if ARGV.size > 99
p Time.utc(2000, m, 1)
p Time.local(2000, m, 3).month
d = "08"
d = 1 if ARGV.size > 99
p Time.utc(2000, 1, d)
p Time.new(2000, 1, d, 0, 0, 0, "+00:00")
y = "1999"
y = 1 if ARGV.size > 99
p Time.utc(y, "mar", 1)
def v(s) = ARGV.size > 99 ? 1 : s
p((Time.utc(2000, 1, 1, v("abc")) rescue $!))
p Time.utc(2000, 1, 1, v("5")).hour
