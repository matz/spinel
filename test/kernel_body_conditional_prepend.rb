# A prepend that a Kernel body may skip is not done in silence: where it runs, it raises.
module N
  def puts(*a) = super("n", *a)
end
module Kernel
  prepend N if $stdout.nil?
  begin
    raise "first"
    prepend N
  rescue => e
    p e.message
  end
end
puts "x"
