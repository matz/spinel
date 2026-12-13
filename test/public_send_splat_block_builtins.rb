# public_send(*args, &block) and send(*args, &block) forwarding to
# optional-argument and fixed-arity builtins in splat_builtin_range.
class Box
  def hello(n = 1) = "hello #{n}"
end

class String
  def stry(*args, &block) = public_send(*args, &block)
end

def fwd(obj, *args, &block)
  obj.public_send(*args, &block)
rescue => e
  "#{e.class}: #{e.message}"
end

def fwd_send(obj, *args, &block)
  obj.send(*args, &block)
rescue => e
  "#{e.class}: #{e.message}"
end

def fwd_named(obj, m, *args, &block)
  obj.public_send(m, *args, &block)
rescue => e
  "#{e.class}: #{e.message}"
end

def fwd_local_blk(obj, b, *args)
  obj.public_send(*args, &b)
rescue => e
  "#{e.class}: #{e.message}"
end

def fwd_sym_blk(obj, *args)
  obj.public_send(*args, &:to_s)
rescue => e
  "#{e.class}: #{e.message}"
end

def fwd_lit(obj, *args)
  obj.public_send(*args) { |x| x.to_s.upcase }
rescue => e
  "#{e.class}: #{e.message}"
end

def fwd_lit_poly(obj, *args)
  seen = []
  res = obj.public_send(*args) { |x| seen << x; x }
  [res, seen]
rescue => e
  "#{e.class}: #{e.message}"
end

p [:user_default, fwd(Box.new, :hello)]
p [:user_frozen, fwd(Box.new, :frozen?)]

p [:center_1, fwd("ab", :center, 4)]
p [:center_2, fwd("ab", :center, 4, "*")]
p [:center_blk, fwd("ab", :center, 4, "*") { :ignored }]
p [:center_0, fwd("ab", :center)]
p [:center_3, fwd("ab", :center, 4, "*", "x")]
p [:center_bad_recv, fwd(123, :center, 4, "*")]
p [:center_bad_recv_0, fwd(123, :center)]
p [:center_bad_recv_3, fwd(123, :center, 4, "*", "x")]
p [:stry_center_2, "ab".stry(:center, 4, "*")]
p [:ljust_1, fwd("ab", :ljust, 4)]
p [:ljust_2, fwd("ab", :ljust, 4, "*")]
p [:rjust_1, fwd("ab", :rjust, 4)]
p [:rjust_2, fwd("ab", :rjust, 4, "*")]
p [:byteslice_1, fwd("abcd", :byteslice, 1)]
p [:byteslice_2, fwd("abcd", :byteslice, 1, 2)]

p [:split_0, fwd("a b c", :split)]
p [:split_1, fwd("a,b,c", :split, ",")]
p [:split_2, fwd("a,b,c", :split, ",", 2)]

m1 = fwd("abc", :match, "b")
p [:match_1, m1.is_a?(MatchData) ? m1[0] : m1]
m2 = fwd("abcb", :match, "b", 2)
p [:match_2, m2.is_a?(MatchData) ? m2.begin(0) : m2]

p [:tr_2, fwd("hello", :tr, "el", "ip")]
p [:tr_s_2, fwd("hello", :tr_s, "l", "r")]

p [:pow_1, fwd(2, :pow, 3)]
p [:pow_2, fwd(2, :pow, 3, 5)]
p [:round_0, fwd(1.56, :round)]
p [:round_1, fwd(1.56, :round, 1)]
p [:floor_0, fwd(1.56, :floor)]
p [:floor_1, fwd(1.56, :floor, 1)]
p [:ceil_0, fwd(1.56, :ceil)]
p [:ceil_1, fwd(1.56, :ceil, 1)]
p [:truncate_0, fwd(1.56, :truncate)]
p [:truncate_1, fwd(1.56, :truncate, 1)]

p [:sum_0, fwd([1, 2, 3], :sum)]
p [:sum_1, fwd([1, 2, 3], :sum, 10)]
p [:sum_blk, fwd([1, 2, 3], :sum) { |x| x * 2 }]
p [:max_0, fwd([3, 1, 2], :max)]
p [:max_1, fwd([3, 1, 2], :max, 2)]
p [:max_blk, fwd(["aa", "b", "ccc"], :max) { |a, b| a.length <=> b.length }]
p [:min_0, fwd([3, 1, 2], :min)]
p [:min_1, fwd([3, 1, 2], :min, 2)]
p [:min_blk, fwd(["aa", "b", "ccc"], :min) { |a, b| a.length <=> b.length }]

h = {}
p [:store_2, fwd(h, :store, :a, 1), h]
a1 = [1, 2]
p [:aset_2, fwd(a1, :[]=, 0, 9), a1]
a2 = [1, 2, 3]
p [:aset_3, fwd(a2, :[]=, 0, 2, 9), a2]
p [:hash_aset_3, fwd({a: 1}, :[]=, :a, 1, 2)]
p [:key_1, fwd({a: 1}, :key?, :a)]
p [:has_key_1, fwd({a: 1}, :has_key?, :a)]
p [:member_1, fwd({a: 1}, :member?, :a)]
p [:value_1, fwd({a: 1}, :value?, 1)]
p [:has_value_1, fwd({a: 1}, :has_value?, 1)]

p [:all_0, fwd([1, 2], :all?)]
p [:all_1, fwd([1, 2], :all?, Integer)]
p [:all_blk, fwd([1, 2], :all?) { |x| x > 0 }]
p [:any_0, fwd([false, 1], :any?)]
p [:any_1, fwd([1, "a"], :any?, String)]
p [:none_0, fwd([false, nil], :none?)]
p [:one_0, fwd([false, 1], :one?)]

p [:send_center_2, fwd_send("ab", :center, 4, "*")]
p [:send_ljust_2, fwd_send("ab", :ljust, 4, "*")]
p [:named_center_1, fwd_named("ab", :center, 4)]
p [:named_center_2, fwd_named("ab", :center, 4, "*")]
p [:named_center_0, fwd_named("ab", :center)]
p [:local_nil_blk, fwd_local_blk("ab", nil, :center, 4, "*")]
p [:local_proc_blk, fwd_local_blk("ab", proc { :x }, :center, 4, "*")]
p [:local_bad_blk, fwd_local_blk("ab", 123, :center, 4, "*")]
p [:local_blk_str_0, fwd_local_blk("ab", nil, :center)]
p [:local_blk_int_0, fwd_local_blk(123, nil, :center)]
p [:sym_blk_center_2, fwd_sym_blk("ab", :center, 4, "*")]
p [:sym_blk_int_0, fwd_sym_blk(123, :center)]
p [:lit_center_2, fwd_lit("ab", :center, 4, "*")]
p [:lit_split_1, fwd_lit("a,b", :split, ",")]
p [:lit_poly_split_1, fwd_lit_poly("a,b", :split, ",")]
p [:lit_poly_split_2, fwd_lit_poly("a,b,c", :split, ",", 2)]
p [:lit_poly_split_str_3, fwd_lit_poly("a,b", :split, ",", 1, 2)]
p [:lit_poly_split_int_3, fwd_lit_poly(123, :split, ",", 1, 2)]
p [:lit_poly_center_2, fwd_lit_poly("ab", :center, 4, "*")]
p [:lit_poly_center_str_0, fwd_lit_poly("ab", :center)]
p [:lit_poly_center_int_0, fwd_lit_poly(123, :center)]
p [:lit_poly_sum_0, fwd_lit_poly([1, 2], :sum)]
p [:lit_poly_sum_1, fwd_lit_poly([1, 2], :sum, 10)]
p [:lit_poly_bad_split, fwd_lit_poly(123, :split, ",")]
