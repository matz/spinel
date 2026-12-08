# spinel: not-cruby -- CRuby removes or rebinds Box::Kind; Spinel compiled the constants as bound once and raises NotImplementedError instead
# The guard of class_body_macro_residual_constant_computed_send_guard, on
# a receiver that may be a Class value or an instance: a Class value raises
# NotImplementedError, an instance takes its own method_missing.
class Ghost
  def method_missing(n, *a) = nil
  def respond_to_missing?(*) = true
end
module Box
  Kind = 1
end
i = ARGV.size
r = [Box, Ghost.new][i]
g = [Ghost.new, Box][i]
nm = [:remove_const, :x][i]
begin
  p r.send(nm, :Kind)
rescue NotImplementedError => e
  puts e.message
end
p g.send(nm, :Kind)
nm2 = [:module_eval, :x][i]
begin
  p r.send(nm2, "Kind = 2")
rescue NotImplementedError => e
  puts e.message
end
p g.send(nm2, "1")
p Box::Kind
