def caught(klass)
  raise klass
rescue => e
  e
end

Failure = Class.new(StandardError) { def tag = :first }
original = Failure
first = caught(Failure)
p first.class.equal?(original), first.tag

Object.send(:remove_const, :Failure)
Failure = Class.new(StandardError) { def tag = :second }
second = caught(Failure)
p second.class.equal?(Failure), second.tag
p first.class.equal?(original), first.tag
p Failure === first, Failure === second, original === first
p caught(original).tag
