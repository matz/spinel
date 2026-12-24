class Conv
  def to_proc = proc { |i| i * 100 }
  def call(i) = -7
end
def fv(a, pr) = a.fill(0, &pr)
p fv([1, 2], proc { |i| i + 5 })
p fv([1, 2], Conv.new)
