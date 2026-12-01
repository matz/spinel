class DefinedFrozenBase
  def parent_m
    1
  end
end

class DefinedFrozenSub < DefinedFrozenBase
  CONST_V = 42
  @@cvar = 7

  def initialize
    @iv = 10
  end

  def check_super
    s = defined?(super)
    [s, s.frozen?]
  end

  def check_yield
    s = defined?(yield)
    [s, s.frozen?]
  end

  def check_all
    x = 1
    $gvar = 2
    vals = [
      defined?(x),
      defined?(@iv),
      defined?(@@cvar),
      defined?($gvar),
      defined?(CONST_V),
      defined?(DefinedFrozenSub::CONST_V),
      defined?(nil),
      defined?(true),
      defined?(false),
      defined?(self),
      defined?(x = 2),
      defined?(x += 1),
      defined?(1 + 2),
      defined?(parent_m),
      defined?(42),
    ]
    vals.each do |s|
      p [s, s.frozen?]
    end
    p check_super
    p(check_yield { 1 })

    s = defined?(x)
    begin
      s << "!"
      puts "MUTATED"
    rescue FrozenError
      puts "FROZEN_ERROR"
    end
  end
end

DefinedFrozenSub.new.check_all
