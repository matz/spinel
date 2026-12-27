# A class's method_missing takes a call whose name is a class method of a
# builtin that the value never holds.
class Hook; def self.method_missing(n, *a, **k) = [n, a, k]; def self.respond_to_missing?(*) = true; end
class Plain; end
def held(k) = k.compile("a", timeout: 1)
def held_none(k) = k.new_seed
p held(Hook), held_none(Hook)
begin
  held(Plain)
rescue NoMethodError => e
  puts e.message
end
