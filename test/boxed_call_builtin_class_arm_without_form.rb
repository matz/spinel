# Encoding.find takes a name. A call of `find` with a block alone, on a value that may be Encoding, is written for the
# other values it may be.
def look(rows, key)
  rows.find { |r| r == key }
end

p look([Encoding, [1, 2]][1 - ARGV.size], 2)
p look({ 1 => 2 }, [1, 2])
p look(1..3, 5)

def first_of(v) = v.find
p first_of([[3], Encoding][ARGV.size]).class

def named(v) = v.find("utf-8")
p named([Encoding, [1]][ARGV.size])
