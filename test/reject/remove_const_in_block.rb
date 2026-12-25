module N
  U = 2
  def self.drop(o) = o.instance_eval { remove_const(:U) }
end
p N.drop(N)
