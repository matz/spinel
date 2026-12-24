class W
  def plugin_a_init = "A"
  def plugin_b_init = "B"
  def other = "O"
end
w = W.new
n = ARGV.empty? ? "a" : "b"
m = "plugin_#{n}_init"
o = m
o.replace("other")
p w.send(m)
