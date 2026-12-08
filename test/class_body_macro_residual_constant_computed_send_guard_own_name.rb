# spinel: not-cruby -- CRuby removes Box::Kind; Spinel compiled the constants as bound once and raises NotImplementedError instead
# The guard of class_body_macro_residual_constant_computed_send_guard,
# where the program defines a method of the guarded name: Other's own
# remove_const answers for Other, and a Class value that reaches the
# builtin one (Box, through the same send) is still guarded.
class Other
  def self.remove_const(x) = :mine
end
module Box
  Kind = 1
end
i = ARGV.size
nm = [:remove_const, :x][i]
p Other.send(nm, :Kind)
[Other, Box].each do |r|
  begin
    p r.send(nm, :Kind)
  rescue NotImplementedError => e
    puts e.message
  end
end
p Box::Kind
