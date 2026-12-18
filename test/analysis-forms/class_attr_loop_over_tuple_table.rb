# A class body's attribute loop over a table of pairs, a constant or the
# literal itself, takes each pair apart into its block's variables.
TABLE = [[:format, "json"], [:local, "yes"]]

class C
  TABLE.each { |name, _default| attr_accessor name }
  [[:size, 1], [:mode, 2]].each { |n, v| define_method(n) { v } }
end

c = C.new
c.format = "msgpack"
p c.format, c.size, c.mode
p C.instance_methods(false).sort
