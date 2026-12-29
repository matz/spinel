# A class method defines methods in a loop, and each round calls another class
# method, with a local made before the loop, the loop's parameter or a local of
# the round.
class Example
  def self.emit(x)
    puts x
  end

  def self.pair(x, y)
    puts "#{x}-#{y}"
  end

  def self.make(*names)
    label = :ok
    names.each do |n|
      emit(label)
      emit(n)
      define_method(n) { n }
    end
  end

  def self.twice(*names)
    names.each do |n|
      k = 1
      emit(k)
      k = 2
      emit(k)
      next if n == :c
      define_method(n) { k }
    end
  end

  def self.grid(*names)
    label = :at
    names.each do |n|
      [1, 2].each do |i|
        pair(label, i)
        define_method("#{n}#{i}") { i }
      end
    end
  end

  make :a, :b
  twice :c, :d
  grid :e, :f
end
x = Example.new
p x.a, x.b, x.d, x.e1, x.f2, Example.instance_methods(false).sort
