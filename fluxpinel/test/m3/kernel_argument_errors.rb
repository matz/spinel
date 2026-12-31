class Plain
  def method_missing(name, *) = [:missing, name]
end

def check
  p yield
rescue ArgumentError, LocalJumpError => e
  p [e.class, e.message]
end

[Plain.new, Object.new, "a", 1, nil].each do |o|
  check { o.frozen?(1) }
  check { o.hash(1) }
  check { o.itself(1) }
  check { o.is_a? }
  check { o.instance_variable_get }
  check { o.instance_variable_set(:@x) }
  check { o.tap }
  check { o.tap(1) }
end
class Plain
  def itself(x) = x
  def tap = :tap
  undef_method :is_a?
end
p Plain.new.itself(5), Plain.new.tap, Plain.new.is_a?
