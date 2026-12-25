# spinel: not-cruby -- CRuby answers the module's Module#=== through the Method
# A Method of a builtin module CRuby holds under a builtin class raises
# NotImplementedError where the capture runs; the rest goes on.
module Wrap; include IO::WaitWritable; end
class W; include Wrap; end
p IO::WaitWritable === W.new
begin
  p IO::WaitWritable.method(:===).call(W.new)
rescue NotImplementedError => e
  puts e.class
end
p :after
