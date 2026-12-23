#   spinel: 1 refusal, nothing written
module A; module Reg; end; end
module B; end
begin
  B::Reg.instance_variable_set(:@x, 1)
  puts "set"
rescue NameError => e
  puts "NameError"
end
p A::Reg.instance_variable_get(:@x)
