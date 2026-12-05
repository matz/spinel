# A send with a run-time name and a keyword argument, inside a block that a
# yielding method runs, in a program where a class defines
# respond_to_missing?. The send's name can be respond_to_missing?, so the
# send has a case for it, and the case builds the keyword Hash from the
# argument values.
class A
  def run(a, k:) = [a, k]
  def two(a, k: 0, j: 0) = a + k + j
end
class M
  def respond_to_missing?(*) = true
end
def try
  p yield
end
$n = 0
def bump = ($n += 1)
m = "ru" + "n"
[A.new, A.new].each do |o|
  try { o.send(m, 1, k: 2) }
  try { o.send(m, bump, k: bump) }
  try { o.__send__(m, "s", k: [bump]) }
end
t = "tw" + "o"
[A.new].each do |o|
  try { o.send(t, 1, k: 2, j: bump) }
  try { o.public_send(t, bump, j: 4) }
end
p $n
