# A subclass's override of a yielding top-level def, made by a define_method
# that did not run: a call with a block from the superclass runs the top-level
# def.
def tick
  yield 1
  [1]
end

class A
  def go
    tick do |x|
      puts "#{self.class} #{x}"
      break if x > 5
    end
    :done
  end
end

class Modifier < A
  define_method(:tick) { |&b| b.call(9) } if ARGV.size > 0
end

class InAnd < A
  ARGV.size > 0 && define_method(:tick) { |&b| b.call(9) }
end

class InEach < A
  ARGV.each { define_method(:tick) { |&b| b.call(9) } }
end

[A, Modifier, InAnd, InEach].each { |k| p k.new.go }
