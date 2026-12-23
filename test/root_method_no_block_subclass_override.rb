# Object's method that yields, called without a block where a subclass has
# its own: the call runs the receiver's and answers its value, for a name
# that every object answers (`tap`) too.
class Object
  def part
    return :none unless block_given?
    yield 1
  end

  def tap
    return 7 unless block_given?
    yield 1
  end
end

class Base
  def last = part
  def both
    r = tap
    p r, tap { |x| x + 1 }
    r
  end
  def on_self = [self.part, self.tap]
end

class Yields < Base
  def part = yield(9)
  def tap = yield(9)
end

class Asks < Base
  def part = block_given? ? yield(9) : "asks"
  def tap = block_given? ? yield(9) : nil
end

class Plain < Base
  def part = 1.5
  def tap = [:plain]
end

[Base.new, Yields.new, Asks.new, Plain.new].each do |o|
  %i[last both on_self].each do |m|
    p(case m
      when :last then o.last
      when :both then o.both
      else o.on_self
      end)
  rescue LocalJumpError => e
    puts "#{e.class}: #{e.message}"
  end
end

o = Asks.new
o = Base.new if ARGV.size > 0
p o.part, o.tap, o.part { |x| x }
