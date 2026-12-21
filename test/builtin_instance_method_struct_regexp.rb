# Struct's and Regexp's UnboundMethods: captured, shown, and bound to
# instances of classes Struct.new made and to regexps, as CRuby's.
Pt = Struct.new(:x)
Pq = Struct.new(:a, :b)
size = Struct.instance_method(:size)
p size, size.owner, size.name
objs = [Pt.new(1), Pq.new(1, 2)]
objs = objs.reverse if ARGV.size > 3
objs.each { |o| p size.bind_call(o), size.bind(o).call }
src = Regexp.instance_method(:source)
p src, src.owner
res = [/ab+/, /x|y/i]
res = res.reverse if ARGV.size > 3
res.each { |r| p src.bind_call(r), src.bind(r).call }
