require "delegate"

class Wrapper < SimpleDelegator
end

class Target
  def greet(value, suffix: "!")
    result = value + suffix
    block_given? ? yield(result) : result
  end

  private def hidden = :hidden
end

w = Wrapper.new(Target.new)
p w.respond_to?(:greet), w.respond_to?(:hidden), w.respond_to?(:absent)
p w.greet("hello")
p w.greet("hello", suffix: "?") { |s| s.upcase }
begin
  w.absent
rescue NoMethodError => e
  p e.class
end
