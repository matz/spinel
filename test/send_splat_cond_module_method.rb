# A send by a run-time name that splats its arguments, on a class value that
# may be one of several classes, reaches a Module method a run-time condition
# defines (Active Support's `redefine_method` under `unless :to_s.to_s.frozen?`,
# called through Object#try's `public_send(*args, &block)`).
class Target; end
class Other; end

def via(k, name, *args, &block) = k.public_send(name, *args, &block)
def try_it(k, *a, &b) = k.public_send(*a, &b)

[Target, Other].each do |k|
  p(begin; via(k, :redefine_it, :early); rescue NoMethodError => e; e.class; end)
end

unless ENV["SPINEL_TEST_NEVER_SET"]
  class Module
    def redefine_it(method, &block) = (block ? "#{name}.#{method} with #{block.call}" : "#{name}.#{method} bare")
  end
end

[Target, Other].each do |k|
  p via(k, :redefine_it, :a)
  p via(k, :redefine_it, :b) { 2 }
  p try_it(k, :redefine_it, :c) { 3 }
  p(begin; via(k, :redefine_it); rescue ArgumentError => e; e.message; end)
end
