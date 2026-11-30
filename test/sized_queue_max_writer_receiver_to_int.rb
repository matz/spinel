# Queue#max= on a plain Queue raises NoMethodError with the receiver and the
# argument, and SizedQueue#max= converts its argument with the argument's
# to_int, on a typed and a boxed receiver.
class Three
  def to_int = 3
end

q = Queue.new
begin
  q.max = 2
rescue NoMethodError => e
  p [:typed, e.message, e.receiver.equal?(q), e.args, e.name]
end
begin
  q.max = Three.new
rescue NoMethodError => e
  p [:typed_obj, e.receiver.equal?(q), e.args.map(&:class)]
end
boxed = [Queue.new, 1][0]
begin
  boxed.max = 2
rescue NoMethodError => e
  p [:boxed, e.receiver.equal?(boxed), e.args]
end

sq = SizedQueue.new(1)
sq.max = Three.new
p [:typed_to_int, sq.max]
bsq = [SizedQueue.new(1), 1][0]
bsq.max = Three.new
p [:boxed_to_int, bsq.max]
begin
  sq.max = Object.new
rescue TypeError => e
  p [:no_to_int, e.message]
end
