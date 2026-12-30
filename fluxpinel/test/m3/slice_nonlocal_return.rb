# Non-local return from slice_before, slice_after, slice_when and chunk_while
# predicates during internal iteration, lazy early stop on endless sources,
# and external iteration via next / peek / rewind.

def ret_to_a(kind)
  case kind
  when :after then [1, 2, 3].slice_after { |x| return [:after, x] if x == 2; false }.to_a
  when :before then [1, 2, 3].slice_before { |x| return [:before, x] if x == 2; false }.to_a
  when :when then [1, 2, 3].slice_when { |a, b| return [:when, a, b] }.to_a
  when :chunk then [1, 2, 3].chunk_while { |a, b| return [:chunk, a, b] }.to_a
  end
  :wrong
end
p [:ret_to_a, ret_to_a(:after), ret_to_a(:before), ret_to_a(:when), ret_to_a(:chunk)]

def ret_consumers
  out = []
  out << -> { [1, 2].slice_after { return :entries }.entries; :wrong }.call
  out << -> { [1, 2].slice_after { return :each }.each { }; :wrong }.call
  out << -> { [1, 2].slice_after { return :first0 }.first; :wrong }.call
  out << -> { (1..).slice_after { |x| return [:first1, x] if x == 2; false }.first(1); :wrong }.call
  out << -> { (1..).slice_before { |x| return [:take1, x] if x == 3; false }.take(1); :wrong }.call
  out << -> { [1, 2].slice_when { |a, b| return [:map, a, b] }.map { |c| c }; :wrong }.call
  out << -> { [1, 2].chunk_while { |a, b| return [:find, a, b] }.find { true }; :wrong }.call
  out << -> { [1, 2].slice_after { return :any }.any? { true }; :wrong }.call
  out << -> { [1, 2].slice_after { return :with_index }.with_index { |c, i| [c, i] }; :wrong }.call
  out << -> { [1, 2].slice_after { return :with_object }.with_object([]) { |c, a| a << c }; :wrong }.call
  out << -> { [1, 2].slice_after { return :lazy }.lazy.take(1).force; :wrong }.call
  out
end
# Lambda return only leaves the lambda; verify method-level return for each consumer too.
def ret_each_m
  [1, 2].slice_after { return :each_m }.each { }
  :wrong
end
def ret_first_m
  (1..).slice_after { |x| return [:first_m, x] if x == 2; false }.first(1)
  :wrong
end
def ret_take_m
  (1..).slice_before { |x| return [:take_m, x] if x == 3; false }.take(1)
  :wrong
end
def ret_map_m
  [1, 2].slice_when { |a, b| return [:map_m, a, b] }.map { |c| c }
  :wrong
end
def ret_find_m
  [1, 2].chunk_while { |a, b| return [:find_m, a, b] }.find { true }
  :wrong
end
def ret_any_m
  [1, 2].slice_after { return :any_m }.any? { true }
  :wrong
end
def ret_with_index_m
  [1, 2].slice_after { return :wi_m }.with_index { |c, i| [c, i] }
  :wrong
end
def ret_with_object_m
  [1, 2].slice_after { return :wo_m }.with_object([]) { |c, a| a << c }
  :wrong
end
def ret_entries_m
  [1, 2].slice_after { return :entries_m }.entries
  :wrong
end
def ret_lazy_m
  (1..).slice_after { |x| return [:lazy_m, x] if x == 2; false }.lazy.take(1).force
  :wrong
end
p [:ret_consumers, ret_consumers]
p [:ret_methods, ret_each_m, ret_first_m, ret_take_m, ret_map_m, ret_find_m,
   ret_any_m, ret_with_index_m, ret_with_object_m, ret_entries_m, ret_lazy_m]

# Nested slice enumerators and generator Enumerator source
def ret_nested_outer
  [1, 2, 3, 4].slice_after(&:odd?).slice_after { |c| return [:outer, c] }.to_a
  :wrong
end
def ret_nested_inner
  [1, 2, 3, 4].slice_after { |x| return [:inner, x] if x == 2; false }.slice_after { false }.to_a
  :wrong
end
def ret_from_gen
  gen = Enumerator.new { |y| i = 0; loop { i += 1; y << i } }
  gen.slice_after { |x| return [:gen, x] if x == 3; false }.first(1)
  :wrong
end
p [:ret_nested, ret_nested_outer, ret_nested_inner, ret_from_gen]

# Escaped slice Enumerator raises LocalJumpError when enclosing method has returned
def make_escaped
  [1, 2].slice_after { return :escaped }
end
begin
  make_escaped.to_a
  p :wrong
rescue LocalJumpError => e
  p [:escaped, e.message]
end

# break in predicate raises LocalJumpError; next acts as predicate result
begin
  [1, 2, 3].slice_after { |x| break :nope if x == 2; false }.to_a
  p :wrong
rescue LocalJumpError => e
  p [:pred_break, e.message]
end
p [:pred_next, [1, 2, 3, 4].slice_after { |x| next true if x == 2; false }.to_a]

# Lazy early stop on endless Range and endless Enumerator.new
seen = []
r1 = (1..).slice_after { |x| seen << x; x % 2 == 0 }.first(2)
p [:inf_first2, r1, seen]

seen = []
r2 = (1..).slice_before { |x| seen << x; x % 3 == 0 }.take(2)
p [:inf_take2, r2, seen]

seen = []
r3 = (1..).slice_after { |x| seen << x; x % 2 == 0 }.each { |c| break [:broke, c] }
p [:inf_break, r3, seen]

seen = []
gen = Enumerator.new { |y| i = 0; loop { i += 1; seen << i; y << i } }
r4 = gen.slice_when { |a, b| b % 3 == 0 }.first(1)
p [:gen_first1, r4, seen]

# Pattern form lazy early stop
p [:pat_first2, (1..).slice_after(2).first(1)]
p [:pat_before, (1..).slice_before(3).first(1)]

# External iteration stays on generator fiber (next, peek, rewind, LocalJumpError on return)
e = (1..).slice_after { |x| x % 2 == 0 }
p [:ext, e.next, e.peek, e.next]
e.rewind
p [:ext_rewind, e.next]

def ret_external
  e = [1, 2].slice_after { return :ext_ret }
  begin
    e.next
    :wrong
  rescue LocalJumpError => ex
    [:ext_lje, ex.message]
  end
end
p ret_external

# Saved-block each(&b) escape: calling the saved block after slice_*.each / to_a / with_index returns
saved_cls = Class.new do
  include Enumerable
  attr_reader :saved
  def each(&b); @saved = b; yield 1; end
end
def run_saved_each(s)
  out = []
  s.slice_after(1).each { |c| out << c }
  out
end
def run_saved_wi(s)
  out = []
  s.slice_after(1).with_index(10).each { |c, i| out << [c, i] }
  out
end
def run_saved_break(s)
  s.slice_after(1).each { |c| break c if c == [2] }
end
def run_saved_for(s)
  out = []
  for c in s.slice_after(1)
    out << c
  end
  out
end
def run_saved_for_wi(s)
  out = []
  for c, i in s.slice_after(1).with_index(10)
    out << [c, i]
  end
  out
end
def clobber_stack(n)
  a = n + 1
  b = n + 2
  n > 0 ? clobber_stack(n - 1) : a + b
end
s_each = saved_cls.new
r_each = run_saved_each(s_each)
p [:saved_each, r_each]
clobber_stack(50)
p [:saved_each_call, s_each.saved.call(1), r_each]

s_toa = saved_cls.new
r_toa = s_toa.slice_after(1).to_a
clobber_stack(50)
p [:saved_to_a, s_toa.saved.call(1), r_toa]

s_wi = saved_cls.new
r_wi = run_saved_wi(s_wi)
clobber_stack(50)
p [:saved_wi, s_wi.saved.call(1), r_wi]

s_f1 = saved_cls.new
r_f1 = s_f1.slice_after(1).first(1)
p [:saved_first1, r_f1]
clobber_stack(50)
p [:saved_first1_call, s_f1.saved.call(1)]

s_brk = saved_cls.new
run_saved_break(s_brk)
clobber_stack(50)
begin
  s_brk.saved.call(2)
  p :wrong
rescue LocalJumpError => ex
  p [:saved_break, ex.message]
end

s_for = saved_cls.new
r_for = run_saved_for(s_for)
p [:saved_for, r_for]
clobber_stack(200)
GC.start
p [:saved_for_call, s_for.saved.call(1)]

s_for_wi = saved_cls.new
r_for_wi = run_saved_for_wi(s_for_wi)
p [:saved_for_wi, r_for_wi]
clobber_stack(200)
GC.start
p [:saved_for_wi_call, s_for_wi.saved.call(1)]

# Chained blockless Enumerators on a slice Enumerator preserve caller-context return
def ret_chain_wi_to_a
  [1, 2, 3].slice_after { |x| return :wi_to_a if x == 2; false }.with_index(10).to_a
  :wrong
end
def ret_chain_wi_each
  [1, 2, 3].slice_after { |x| return :wi_each if x == 2; false }.with_index(10).each { }
  :wrong
end
def ret_chain_wi_first
  (1..).slice_after { |x| return :wi_first if x == 2; false }.with_index(10).first(1)
  :wrong
end
def ret_chain_wi_lazy
  (1..).slice_after { |x| return :wi_lazy if x == 2; false }.with_index(10).lazy.take(1).force
  :wrong
end
def ret_chain_ewi_to_a
  [1, 2, 3].slice_after { |x| return :ewi_to_a if x == 2; false }.each_with_index.to_a
  :wrong
end
def ret_chain_map_to_a
  [1, 2, 3].slice_after { |x| return :map_to_a if x == 2; false }.map.to_a
  :wrong
end
def ret_chain_map_each
  [1, 2, 3].slice_after { |x| return :map_each if x == 2; false }.map.each { |c| c }
  :wrong
end
def ret_chain_map_wi_to_a
  [1, 2, 3].slice_after { |x| return :map_wi_to_a if x == 2; false }.map.with_index(10).to_a
  :wrong
end
def ret_chain_wo_to_a
  [1, 2, 3].slice_after { |x| return :wo_to_a if x == 2; false }.with_object([]).to_a
  :wrong
end
def ret_chain_ewo_to_a
  [1, 2, 3].slice_after { |x| return :ewo_to_a if x == 2; false }.each_with_object([]).to_a
  :wrong
end
def ret_chain_select_to_a
  [1, 2, 3].slice_after { |x| return :select_to_a if x == 2; false }.select.to_a
  :wrong
end
def ret_chain_slice2_to_a
  [1, 2, 3].slice_after { |x| return :slice2_to_a if x == 2; false }.each_slice(2).to_a
  :wrong
end
def ret_chain_cons2_to_a
  [1, 2, 3].slice_after { |x| return :cons2_to_a if x == 2; false }.each_cons(2).to_a
  :wrong
end
def ret_chain_to_enum_to_a
  [1, 2, 3].slice_after { |x| return :to_enum_to_a if x == 2; false }.to_enum.to_a
  :wrong
end
p [:ret_chain, ret_chain_wi_to_a, ret_chain_wi_each, ret_chain_wi_first, ret_chain_wi_lazy,
   ret_chain_ewi_to_a, ret_chain_map_to_a, ret_chain_map_each, ret_chain_map_wi_to_a,
   ret_chain_wo_to_a, ret_chain_ewo_to_a, ret_chain_select_to_a, ret_chain_slice2_to_a,
   ret_chain_cons2_to_a, ret_chain_to_enum_to_a]

# Normal results, lazy early stop, break, and external iteration on chained slice Enumerators
ec = [1, 2, 3, 4].slice_after { |x| x.even? }
p [:chain_vals,
   ec.with_index(10).to_a,
   ec.each_with_index.to_a,
   ec.map.to_a,
   ec.map.with_index(10).each { |c, i| [c.size, i] },
   ec.select.with_index(10).each { |c, i| i == 10 },
   ec.with_object(:m).to_a,
   ec.with_object([]).each { |c, a| a << c },
   ec.each_with_index { },
   ec.with_index(10).each { }]
p [:chain_lazy,
   (1..).slice_after { |x| x.even? }.with_index(10).first(2),
   (1..).slice_after { |x| x.even? }.with_index(10).each { |c, i| break [c, i] if i == 11 },
   (1..).slice_after { |x| x.even? }.map.each { |c| break c }]
ewi = (1..).slice_after { |x| x.even? }.with_index(10)
p [:chain_ext, ewi.next, ewi.peek, ewi.next]
ewi.rewind
p [:chain_ext_rw, ewi.next]
