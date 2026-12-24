class R
  def respond_to_missing?(n, p = false) = n == :dyn
end
p R.new.respond_to?(:dyn)
r = R.new
p r.respond_to?(:dyn)
x = [R.new, 1].first
p x.respond_to?(:dyn)
