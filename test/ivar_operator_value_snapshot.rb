class Counter
  def run
    @n = 1
    p((@n += 1) + (@n += 2))
    p @n
  end

  def self.run
    @n = 1
    p((@n += 1) == (@n += 2))
    p @n
  end
end

Counter.new.run
Counter.run
@n = "x"
p((@n += "y") + (@n += "z"))
p @n

class Fixed
  attr_reader :n
  def initialize
    @n = 8
  end
end

fixed = Fixed.new.freeze
begin
  fixed.instance_eval { @n /= 0 }
rescue => e
  p e.class
end
begin
  fixed.instance_eval { p (@n += (p :right; 2)) }
rescue => e
  p e.class
end
p fixed.n

class Nullable
  def run
    @n = 1
    begin
      @n += (p :set_nil; @n = nil; freeze; 1)
    rescue => e
      p e.class
    end
    p @n
    begin
      @n += (p :nil_operand; 1)
    rescue => e
      p e.class
    end
  end
end

Nullable.new.run

class TwoNils
  def run
    @n = ARGV.empty? ? nil : 1
    begin
      @n += (1 / 0)
    rescue => e
      p e.class
    end
    @n += (p :argument; ARGV.empty? ? nil : 1)
  end
end

begin
  TwoNils.new.run
rescue => e
  p e.class
end
