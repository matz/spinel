printf("a\0b\n")
printf("%s\n", "x\0y")

srand(42)
rand(10)
a1 = rand(10)
srand(42)
_x = rand(10)
b1 = rand(10)
p [:int_lit, a1 == b1]

srand(42)
n = ARGV.empty? ? 10 : 20
rand(n)
a2 = rand(10)
p [:int_dyn, a2 == b1]

srand(42)
rand(10.5)
a3 = rand(10)
srand(42)
_x = rand(10.5)
b3 = rand(10)
p [:float, a3 == b3]

srand(42)
rand(1..10)
a4 = rand(10)
srand(42)
_x = rand(1..10)
b4 = rand(10)
p [:range, a4 == b4]

begin
  rand(Float::NAN)
  p :bad_nan
rescue FloatDomainError
  p :nan_ok
end

begin
  rand(1..)
  p :bad_open
rescue Errno::EDOM
  p :open_ok
end

srand(42)
rand(nil)
a5 = rand(10)
srand(42)
_x = rand
b5 = rand(10)
p [:nil, a5 == b5]

srand(42)
rand(-(10**30))
a6 = rand(10)
srand(42)
_x = rand(10**30)
b6 = rand(10)
p [:neg_big, a6 == b6]

log = []
begin
  rand((log << 1; 1), [(log << 2; "a")])
  p :bad_arity
rescue ArgumentError => e
  p [:arity_ok, log, e.message]
end

log2 = []
begin
  rand((log2 << 1; raise "boom"), [(log2 << 2; "a")])
  p :bad_raise
rescue RuntimeError => e
  p [:raise_order, log2, e.message]
end

h_empty = {}
srand(42)
rand(10, **h_empty)
a7 = rand(10)
p [:kwsplat_empty, a7 == b1]

a_empty = []
srand(42)
rand(*a_empty)
a8 = rand(10)
p [:splat_empty, a8 == b5]

a_one = [10]
srand(42)
rand(*a_one)
a9 = rand(10)
p [:splat_one, a9 == b1]

a_poly = [1..10, "x"][0, 1]
srand(42)
rand(*a_poly)
a10 = rand(10)
p [:splat_poly, a10 == b4]

begin
  a_two = [1, 2]
  rand(*a_two)
  p :bad_splat2
rescue ArgumentError => e
  p [:splat2_ok, e.message]
end

log3 = []
begin
  rand((log3 << 1; 1)..)
  p :bad_open_log
rescue Errno::EDOM
  p [:open_log, log3]
end

rand(1e30)
rand(-1e30)
rand(9223372036854775808.0)
big_f = ARGV.empty? ? 1e30 : 2.0
rand(big_f)
r_big_f = rand(1e30)
p [:big_float_ok, r_big_f.is_a?(Integer) && r_big_f >= 0 && r_big_f < 10**30]
min_a = [-9223372036854775808]
rand(*min_a)
r_min = rand(*min_a)
p [:int_min_ok, r_min.is_a?(Integer) && r_min >= 0 && r_min < 9223372036854775808]

srand(42)
n_min64 = ARGV.empty? ? (-9223372036854775807 - 1) : 1
rand(n_min64)
a_min64 = rand(1000)
srand(42)
v_min64 = rand(n_min64)
b_min64 = rand(1000)
srand(42)
_x = rand(9223372036854775808)
c_min64 = rand(1000)
p [:int_min64_dyn, a_min64 == c_min64, b_min64 == c_min64, v_min64.is_a?(Integer) && v_min64 >= 0 && v_min64 < 9223372036854775808]

srand(42)
n_min32 = ARGV.empty? ? (-2147483647 - 1) : 1
rand(n_min32)
a_min32 = rand(1000)
srand(42)
v_min32 = rand(n_min32)
b_min32 = rand(1000)
srand(42)
_x = rand(2147483648)
c_min32 = rand(1000)
p [:int_min32_dyn, a_min32 == c_min32, b_min32 == c_min32, v_min32.is_a?(Integer) && v_min32 >= 0 && v_min32 < 2147483648]

srand(42)
n_zero = ARGV.empty? ? 0 : 1
rand(n_zero)
a_zero = rand(1000)
srand(42)
v_zero = rand(n_zero)
b_zero = rand(1000)
srand(42)
_x = rand
c_zero = rand(1000)
p [:int_zero_dyn, a_zero == c_zero, b_zero == c_zero, v_zero.is_a?(Float) && v_zero >= 0.0 && v_zero < 1.0]

$stdout.freeze
ok1 = false
begin
  printf("")
  ok1 = true
rescue FrozenError
  ok1 = false
end
ok2 = false
begin
  printf("x")
rescue FrozenError
  ok2 = true
end
raise "frozen stdout printf check failed: ok1=#{ok1} ok2=#{ok2}" unless ok1 && ok2
