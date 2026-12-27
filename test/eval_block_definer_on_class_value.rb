# spinel: not-cruby: CRuby defines the method, where Spinel raises NotImplementedError
# A definer called on self in a class_eval or instance_eval block whose
# receiver is a class only the run gives (an element, a Hash value, a hook's
# base read through one) raises NotImplementedError naming it, as the call
# with that receiver written does, not NoMethodError.
def check
  yield
  puts "ran"
rescue NotImplementedError => e
  puts e.message
rescue NoMethodError => e
  puts "NoMethodError"
end

module Hook
  def self.included(base)
    check { { k: base, j: nil }[:k].class_eval { define_method(:hy) { 5 } } }
  end
end

class U
  include Hook
end

x = [U, 1][0]
check { x.class_eval { alias_method :zz, :to_s } }
check { x.instance_eval { define_method(:w) { 1 } } }
check { x.class_eval { nosuch_thing } rescue puts "NameError" }
