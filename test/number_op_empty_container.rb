# An empty Array or Hash as the operand of a number's comparison is one, in a send of a computed name too.
def compare(v)
  p v.public_send([:==, :itself][ARGV.size], [])
end
compare(1.0)

def t
  p yield
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

def float(v)
  t { v < [] }
  t { v <= {} }
  t { v > [] }
  t { v >= {} }
  t { v == [] }
  t { v != {} }
  t { v <=> [] }
  t { v === [] }
  t { v * [] }
  t { v - {} }
  t { v.send([:<, :itself][ARGV.size], []) }
end
float(1.0)

def int(v)
  t { v < [] }
  t { v <= {} }
  t { v >= [] }
  t { v == [] }
  t { v <=> [] }
end
int(1)

def others(s, y, n)
  p s == [], s != {}, y == [], y != {}, n == [], n == {}
end
others("s", :y, nil)
