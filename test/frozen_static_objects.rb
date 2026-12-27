# ARGF, ENV and the standard streams are static objects: frozen? and freeze on one in a boxed value read and write
# the object's own header
def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
x = [ARGF, ENV, $stdin, $stderr, $stdout, 1]
t { x.first(5).map(&:frozen?) }
t { x[1].freeze }
t { ENV.freeze }
t { x[0].freeze.frozen? }
t { x[2].freeze.frozen? }
t { x[3].freeze.frozen? }
GC.start
t { x.first(5).map(&:frozen?) }
t { x[0].object_id == x.first.object_id }
