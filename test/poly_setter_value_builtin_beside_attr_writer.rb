# The value of `x.default = v` where x may be a Hash or an object whose
# class has `attr_accessor :default`: each receiver takes its own writer
# and the call answers v, for a value of each kind.
class Opt; attr_accessor :default; end
def set(x) = (x.default = 1)
p set({ a: 1 }), set(Opt.new)
def set_s(x) = (x.default = "s")
p set_s({}), set_s(Opt.new)
def set_nil(x) = (x.default = nil)
p set_nil({}), set_nil(Opt.new)
def set_any(x, v) = (x.default = v)
p set_any({}, 2), set_any(Opt.new, :sym), set_any({}, [1])
def keep(x)
  v = (x.default = 3)
  [v, x.default]
end
p keep({}), keep(Opt.new)
h = {}
r = (h.default = 7) if ARGV.empty?
p r, h[:none]
o = [{}, Opt.new][ARGV.size + 1]
p(o.default = 5.5)
p o.default
x = [{}, Opt.new][ARGV.size]
x.default = 9
p x[:k]
def maybe(x, c) = (x.default = (c ? 1 : nil))
p maybe({}, true), maybe({}, false), maybe(Opt.new, true)
def either(x, c) = (x.default = (c ? 1 : "a"))
p either({}, true), either({}, false), either(Opt.new, false)
