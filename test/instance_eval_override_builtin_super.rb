# An override whose super is the builtin's leaves the call with the builtin
class String
  def instance_eval(&b)
    r = super
    r
  end
end
class Symbol
  def instance_exec(*r, z, &) = super(*r, z)
end
p "s".instance_eval { |x| [self, x] }
p :q.instance_exec(1, 2) { |x, y| [x, y] }
