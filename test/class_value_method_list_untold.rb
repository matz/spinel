# spinel: not-cruby -- CRuby lists each class's methods as they are when the call runs; Spinel raises NotImplementedError where the record cannot tell them
# A class held in a value lists its methods as of the load's end. Where a
# def of the class may run after the call (a reopening between two runs of
# a lambda, a def in an exit handler's body), the list is not told: the
# call raises NotImplementedError naming the method and the class, as it
# does for a mixin that may not have run, and the compile warns of it.
# Every class answers these methods, so it is never a NoMethodError.
def attempt(label)
  puts "#{label}: #{yield.inspect}"
rescue NotImplementedError => e
  puts "#{label}: #{e.class}: #{e.message}"
rescue NoMethodError => e
  puts "#{label}: NoMethodError: #{e.message}"
end

held = []
show = ->(tag) { held.each { |k| attempt(tag) { k.instance_methods(false).sort } } }
class Reopened
  def first = 1
end
held << Reopened
show.("during the load")
class Reopened
  def second = 2
end

late = []
at_exit do
  late.each { |k| attempt("in a handler") { k.public_instance_methods(false).sort } }
end
class Grown
  def one = 1
end
late << Grown
at_exit do
  class Grown
    def two = 2
  end
end

# a class whose list the record tells still answers it
class Settled
  def only = 1
end
s = [Settled, nil].first
attempt("settled") { s.instance_methods(false) }
