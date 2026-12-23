class A
  def initialize_clone(o, freeze: nil); puts "A clone #{freeze.inspect}"; super; end
  def initialize_copy(o); puts "A copy"; end
end
A.new.clone(freeze: false)
A.new.clone(freeze: true)
