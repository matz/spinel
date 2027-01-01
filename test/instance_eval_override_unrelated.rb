# An override that has no use for its block leaves the calls that cannot reach it alone: one of the other name, or one in
# a class no receiver here is of
class Integer
  def instance_eval = yield(:own)
end
class Unrelated
  def instance_exec = :unused
  def instance_eval(*a) = a.size
end
p 1.instance_eval { |v| v }
def ev(n) = n.instance_eval { |v| [v, self.class] }
p ev(3)
class String
  def instance_exec(*a) = yield(:str, *a)
end
p "s".instance_exec(1) { |a, b| [a, b] }
