# spinel: gc-stress
# Follow-up coverage for String handle codegen paths after TY_STRBUF retirement.

# 1. Nil-target block call with an unbound side-effecting `||` argument
def make_recv(str, flag)
  flag ? str : nil
end

s1 = +"a"
p make_recv(s1, ARGV.empty?).center(false || (s1 << "b"; 4)) {}
s2 = +"a"
p make_recv(s2, ARGV.empty?).include?(false || (s2 << "b"; "ab")) {}

# 2. `case` with a mutating lambda `when` clause keeps a live String scrutinee
def case_lambda_mut(s)
  case s
  when ->(x) { x << "b"; false }
    :first
  when "ab"
    :matched_after_mut
  else
    :other
  end
end

sc = +"a"
p [case_lambda_mut(sc), sc]

# 3. `catch` with a mutable String tag
tag = +"tok"
res = catch(tag) do |t|
  t << "!"
  throw(t, :caught)
end
p [res, tag]

# 4. `then` preserving handle identity for a mutating block parameter
st = +"hi"
st.then { |x| x << "!" }
p st

# 5. `map!` and `each_with_index.map` on a String array
arr = [+"a", +"b"]
arr.map! { |x| x << "1"; x }
p arr
mapped = arr.each_with_index.map { |x, i| "#{x}:#{i}" }
p mapped

# 6. Conditional attribute `||=` preserving String handle identity
class Holder
  attr_accessor :label
end

h = Holder.new
lbl = +"orig"
h.label ||= lbl
lbl << "_mut"
p [h.label, lbl, h.label.equal?(lbl)]

# 7. Multi-assignment from boxed values into handle-backed String locals
def boxed_pair(flag)
  flag ? [+"p", +"q"] : [1, 2]
end

a, b = boxed_pair(ARGV.empty?)
a = a.to_s
a << "!"
p [a, b]
