class B; def []=(k, v); v << "!"; end; end
class C; def []=(k, v); nil; end; end
x = [C.new]
x.concat([B.new])
r = x[ARGV.size + 1]
h = {"a" => String.new("v")}
h.each { |k, v| r[k] = v }
p h
