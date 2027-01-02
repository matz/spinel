# A call ahead of an override that a class_eval in a block, a condition, a begin or a loop makes takes the builtin's
class Own
  def instance_eval = yield(:cls)
end
p "s".instance_eval { |x| x }
p 3.instance_eval { |x| x }
p :q.instance_eval { |x| x }
[Own.new, "s"].each { |v| p(v.instance_eval { |x| x }) }
i = 0
while i < 2
  p 1.5.instance_eval { |x| x }
  Float.class_eval { def instance_eval = yield(:own) } if i == 1
  i += 1
end
1.times { String.class_eval { def instance_eval = yield(:own) } }
Integer.class_eval { def instance_eval = yield(:own) } if ARGV.empty?
begin
  Symbol.class_eval { def instance_eval = yield(:own) }
end
