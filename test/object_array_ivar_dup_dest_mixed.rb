# An instance variable that holds the copy dup makes of an object Array and
# also an Array of Integers stays a boxed Array, and reads back as written.
class Transport
  def initialize(n) = @n = n
  def n = @n
end
class Mixed
  def initialize
    @jobs = []
    @copy = []
  end
  def push(job) = @jobs.push(job)
  def snapshot = @copy = @jobs.dup
  def replace_copy = @copy = [1, 2]
  def copy = @copy
end
m = Mixed.new
m.push(Transport.new(3))
m.snapshot
p m.copy.map { |t| t.n }
m.replace_copy
p m.copy
