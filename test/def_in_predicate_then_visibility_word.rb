# A def in the predicate of a case or an if runs ahead of the branch: a
# visibility word the branch runs on the method stays in force after the
# statement.
class A
  def self.memoize(n) = n
  case def a1 = 1
  when :a1 then private :a1
  end
  case memoize(def a2 = 2)
  when :a2 then private :a2
  end
  case memoize(def a3 = 3)
  when :zz then 1
  when :a3 then protected :a3
  end
  if memoize(def a4 = 4) == :a4 then private :a4 end
  case (t = memoize(def a5 = 5))
  when :a5 then private :a5
  end
  def a6 = 6
end
p A.private_instance_methods(false).sort
p A.protected_instance_methods(false).sort
p A.public_instance_methods(false).sort
