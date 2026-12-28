# A conversion the program takes away is not there for the builtins that ask
# for it: each does what it does with an object that never had the method.
class Conv
  def to_str = "s1"
  def to_int = 1
  def to_ary = [1, 2]
  def to_a = [7]
end

def try
  r = yield
  p r
rescue => e
  puts "#{e.class}: #{e.message}"
end
def spread(*r) = r.size
def show(x, bx)
  try { "-" + x }
  try { "-" + bx }
  try { "as1".include?(x) }
  try { [10, 20][x] }
  try { [10, 20][bx] }
  try { [0] + x }
  try { [0] + bx }
  try { [x, 9].flatten.size }
  try { [*x, 8].size }
  try { [*bx, 8, 9].size }
  try { spread(*x, 5, 6) }
  try { [1, 2] == bx }
end

a = Conv.new
show(a, [a, 1][0])
p([0] + a)
p [*a, 8].size
class Conv
  remove_method :to_str, :to_int, :to_ary
  undef_method :to_a
end
show(a, [a, 1][0])
try { [0] + a }
p [*a, 8].size
