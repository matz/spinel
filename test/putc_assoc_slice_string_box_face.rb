# putc on a poly receiver, splice value, ENV.assoc, poly slice with held args
require "stringio"
io = [StringIO.new, 1][ARGV.size]
s = +"zq"
r = io.putc(s)
p r
p r.equal?(s)
r2 = [io.putc(s), 0]
p r2[0].equal?(s)
p io.string
$stdout.putc(+"Q")
puts
a = [+"a", +"b", +"c"]
v = +"V"
x = (a[1, 1] = v)
p x.equal?(v)
y = [(a[0, 2] = v), 1]
p y[0].equal?(v)
p a
ENV["SPX_T"] = "envv"
k = +"SPX_T"
pa = ENV.assoc(k)
p pa
p pa[0].equal?(k)
pv = [+"hello world", 5, [1, 2, 3]][ARGV.size]
needle = +"lo w"
p pv.slice(needle)
p pv.slice(needle).equal?(needle)
st = +"ab"
p pv.slice(st.size, 3)
w = [+"m", 3][ARGV.size]
p w.slice(+"m").equal?(w)
