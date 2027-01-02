# defined?(super) in an initialize_dup or initialize_clone is Kernel's method also where the super's arguments do not fit it.
class A; end
class B < A
  def initialize_dup(o, n = 0)
    p defined?(super(o, 1))
    begin
      super(o, 1)
    rescue ArgumentError => e
      puts e.message
    end
  end
  def initialize_clone(o, freeze: nil)
    p defined?(super(o, 1))
    super(o)
  end
end
B.new.dup
B.new.clone
class A
  def initialize_dup(o, n) = puts("A#{n}")
  def initialize_clone(o) = puts("Ac")
end
B.new.dup
B.new.clone
