# public_send in the body of `module Kernel`, and in a singleton method of
# Kernel: self is the module, whose module functions are its public
# singleton methods, so the send reaches Kernel.puts and Kernel.format.
module Kernel
  public_send(:puts, "i")
  p public_send(:format, "%d", 1)
  p((public_send(:no_such_fn_here) rescue $!.class))
  def self.zz = public_send(:puts, "y")
end
Kernel.zz
