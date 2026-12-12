class Store
  attr_reader :log

  def initialize
    @log = []
  end

  def []=(k, v)
    k << "!" if k
    v << "?" if v
    @log << [k.nil? ? :nil : k, v.nil? ? :nil : v]
  end
end

def fwd(target, *args)
  target[args[0]] = args[1]
end

st = Store.new
k0 = +"k"
v0 = +"v"
st[k0] = v0
s_nil = ARGV.length > 99 ? +"x" : nil
k_nil = ARGV.length > 99 ? +"y" : nil
box = ARGV.length > 99 ? {} : st
fwd(box, +"a", s_nil)
fwd(box, k_nil, +"b")
fwd(box, k_nil, s_nil)
p st.log
