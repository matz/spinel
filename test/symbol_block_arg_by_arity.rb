# A value taken out of a call's answer and turned into a proc: only a method that takes the call's
# number of arguments can have answered, on a receiver known at run time alone.
class Two
  def initialize(blk) = @blk = blk
  def parse(arg, rest) = [arg, @blk, rest]
end

class One
  def initialize(name) = @name = name
  def parse(arg) = [arg, @name, nil]
end

class Any
  def parse(*args) = [args.size, :upcase, nil]
end

def run(cb, *args)
  pr = cb.to_proc
  [pr.lambda?, pr.call(*args)]
end

def two(o, v)
  a, cb, b = o.parse(v, 1)
  [a, run(cb, "x#{b}")]
end

def one(o, v)
  a, cb, _ = o.parse(v)
  [a, run(cb, "y")]
end

makers = [Two.new(proc { |s| s + "!" }), Any.new, Two.new(lambda { |s| s * 2 })]
makers.each { |m| p two(m, 5) }
[One.new(:capitalize), One.new(:to_sym), Any.new].each { |m| p one(m, 6) }

begin
  two(One.new(:capitalize), 7)
rescue ArgumentError => e
  puts e.message
end
