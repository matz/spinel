# a store into a container that a value of any class holds, or a builtin's block is handed
class A
  def v = :a
end
class B
  def v = :b
end
def pass(x) = x
n = ARGV.size
any = [[[A.new]], { k: [A.new] }, 3]
# an element, a merged one and a copy of a container behind a value of any class
any[n][0] << B.new
p any[n][0].map(&:v)
y = any[n].first
y << B.new
p any[n][0].size, any[n][0].last.v
any[n].concat([[B.new]])
p any[n].last[0].v
any[n + 1].merge!({ z: [B.new] })
p any[n + 1][:z][0].v
any[n + 1].fetch(:k).push(B.new)
p any[n + 1][:k].map(&:v)
pass(any[n].dup)[0] << B.new
p any[n][0].map(&:v)
any[n].each { |r| r << B.new }
p any[n].map { |r| r.last.v }
any[n].tap { |r| r << [B.new] }
p any[n].last.first.v
any[n].each_slice(2) { |r| r[0] << A.new }
p any[n][0].last.v
any[n].each_with_object([]) { |r, m| m << r.last; r << m[0] }
p any[n][0].last.v
any[n].instance_exec(any[n][0]) { |r| r << B.new }
p any[n][0].last.v
