# spinel: reject-unsupported: Object#define_singleton_method is not supported by AOT compilation
# A Proc value given to define_singleton_method in a loop, on a constant's object that is cloned: the clone would share
# the method's Proc.
FIXED = Object.new
copies = []
[proc { :a }, proc { :b }].each do |run|
  p FIXED.define_singleton_method(:run, &run)
  copies << FIXED.clone
end
p copies.map(&:run)
