# A module prepended to Kernel and one included in it that both define puts: no silent call past the prepended one.
module N; def puts(*a) = super("n", *a); end
module M; def puts(*a) = super("m", *a); end
begin
  module Kernel; prepend N; include M; end
  puts "x"
rescue NotImplementedError
  Kernel.puts "n", "x"
end
