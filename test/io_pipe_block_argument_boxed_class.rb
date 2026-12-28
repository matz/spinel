# IO.pipe(&blk) on a value that holds the class answers the block's value.
def id(v) = v
id("s") if ARGV.size > 99
def on(c, b) = c.pipe(&b)
pr = proc { |r, w| w.write("pr"); w.close; r.read }

p id(IO).pipe(&pr)
x = id(IO).pipe(&pr)
p x
p on(id(IO), pr)
n = id(IO).pipe(&proc { |r, w| [r.closed?, w.closed?].size })
p n
none = ARGV.size > 5 ? pr : nil
r, w = id(IO).pipe(&none)
p r.class, w.class
r.close
w.close
