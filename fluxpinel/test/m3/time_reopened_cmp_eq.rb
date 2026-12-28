# frozen_string_literal: true
# Container equality (Array#==, Hash#==, Array#include?, Array#index,
# Array#-) calls a reopened Time#<=> and Time#==, same as CRuby's
# Comparable#== over Time#<=>.

# 1. Singleton <=> on a single Time instance
t_sing = Time.utc(2020, 1, 1)
def t_sing.<=>(other)
  other == "sing" ? 0 : super
end
p [:sing, [t_sing] == ["sing"], [t_sing] == ["other"], [t_sing] == [Time.utc(2020, 1, 1)], [t_sing] == [t_sing]]

# 2. Reopened Time#<=> (like coercion layers)
$cmp_calls = 0
class Time
  alias orig_cmp <=>
  def <=>(other)
    $cmp_calls += 1
    return 0 if other.is_a?(String) && other == "match"
    return orig_cmp(Time.at(other)) if other.is_a?(Integer)
    orig_cmp(other)
  end
end

t = Time.at(10)
$cmp_calls = 0
p [:same, [t] == [t], :calls, $cmp_calls]
p [:str_eq, [t] == ["match"], [t] == ["nope"], [[t, 1]] == [["match", 1]]]
p [:int_eq, [t] == [10], [t] == [11], { a: t } == { a: 10 }, { a: t } == { a: 11 }]
p [:arr_ops, [t].include?("match"), [t].include?(10), [t].index("match"), [t, 99] - [10]]
p [:time_eq, [t] == [Time.at(10)], [t] == [Time.at(11)]]
p [:neg_big, [t] == [-1], [t] == [-1.5], [t] == [1 << 62], [t] == [-(1 << 62)], [t].include?(-10)]

# Mutual recursion guard with an object whose <=> calls o <=> self
class R
  def <=>(o)
    o <=> self
  end
end
p [:recur, [t] == [R.new], [t].include?(R.new)]

# 3. High-bit 64-bit integers and distinct primitive tags do not collide in recursion guard
class Time
  def <=>(other)
    return 0 if other == (1 << 60)
    return 0 if other == 0 && [self].include?(1 << 60)
    return 0 if other == -(1 << 60)
    return 0 if other == 1 && [self].include?(-(1 << 60))
    return 0 if other.equal?(false) && [self].include?(1 << 60)
    return 0 if other.nil? && [self].include?(false)
    return 0 if other == 0.0 && [self].include?(nil)
    orig_cmp(other)
  end
end
p [:high_bits, [t].include?(0), [t].include?(1 << 60), [t].include?(1), [t].include?(-(1 << 60)), [t].include?(2)]
p [:tag_distinction, [t].include?(false), [t].include?(nil), [t].include?(0.0)]

# 4. Recursive Time#<=> calling == or [self] == [other], exception unwind, and nonrecursive <=>
$time_cmp_mode = :recur_eq
$time_cmp_boom = false
class Time
  def <=>(other)
    if $time_cmp_boom
      $time_cmp_boom = false
      raise "cmp boom"
    end
    case $time_cmp_mode
    when :recur_eq
      return 0 if self == other
      1
    when :recur_eq_inv
      return 1 if self == other
      0
    when :recur_arr
      return 0 if [self] == [other]
      1
    when :recur_lt
      return 0 if self == other
      -1
    when :always_one
      1
    else
      return 0 if other.equal?(:match_sym)
      orig_cmp(other)
    end
  end
end
ta = Time.at(1)
tb = Time.at(1)
tc = Time.at(2)
p [:recur_eq, ta == tb, [ta] == [tb], ta == ta, [ta] == [ta], ta == tc, [ta] == [tc]]
$time_cmp_mode = :recur_eq_inv
p [:recur_eq_inv, ta == tb, [ta] == [tb], ta < tc]
$time_cmp_mode = :recur_arr
p [:recur_arr, ta == tb, [ta] == [tb]]
$time_cmp_mode = :recur_lt
p [:recur_lt, ta < tc, ta > tc, ta == tc, [ta] == [tc]]
$time_cmp_mode = :always_one
p [:nonrecur_one, ta == tb, [ta] == [tb], ta == ta, [ta] == [ta]]

$time_cmp_mode = :recur_eq
$time_cmp_boom = true
p [:exc_unwind, (begin; [ta] == [tb]; rescue => e; [e.class, e.message]; end)]
p [:after_exc_recur, ta == tb, [ta] == [tb]]
$time_cmp_mode = :orig
p [:after_exc_orig, ta == tb, [ta] == [tb], [ta] == [:match_sym]]

# 5. Directly reopened Time#==
class Time
  alias orig_eq ==
  def ==(other)
    return true if other == :tag
    orig_eq(other)
  end
end
p [:reopen_eq, [t] == [:tag], [t] == [:other], [t] == [:match_sym], [t] == [Time.at(10)]]
