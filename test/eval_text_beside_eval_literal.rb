# spinel: not-cruby
# A literal "eval" which names no method written leaves the call raising.
src = ARGV.size > 0 ? "1" : "1+1"
puts "eval"
names = [:eval, "class_eval"]
p names
begin
  self.send(:eval, src)
rescue NotImplementedError
  p :not_implemented
end
begin
  String.class_eval(src)
rescue NotImplementedError
  p :not_implemented
end
