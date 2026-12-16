# Rescue operands naming a non-class value via a constant path (builtin
# value constants like Float::INFINITY and runtime paths like $g::X or k::X
# inside a dispatch arm) must evaluate the operand at runtime and raise
# TypeError, while runtime paths to an exception class still match.
# Also exercises direct and nested yield arguments whose inputs widen in late
# analysis passes.

class A
  X = 123
end

class B
  X = "hi"
end

class C
  Y = 10
end

class D
  Y = 20
end

class M
  class MyErr < StandardError; end
end

$g = A
begin
  begin
    raise "boom"
  rescue $g::X
    puts :bad
  end
rescue TypeError => e
  p [:gvar_hetero, e.class]
end

$g_homo = C
begin
  begin
    raise "boom"
  rescue $g_homo::Y
    puts :bad
  end
rescue TypeError => e
  p [:gvar_homo, e.class]
end

res = [A, B].map do |k|
  begin
    begin
      raise "boom"
    rescue k::X
      :bad
    end
  rescue TypeError
    :type_error
  end
end
p [:arm_hetero, res]

res2 = [C, D].map do |k|
  begin
    begin
      raise "boom"
    rescue k::Y
      :bad
    end
  rescue TypeError
    :type_error
  end
end
p [:arm_homo, res2]

begin
  begin
    raise "boom"
  rescue Float::INFINITY
    puts :bad
  end
rescue TypeError => e
  p [:builtin_const, e.class]
end

klass = M
begin
  raise M::MyErr
rescue klass::MyErr
  puts :matched_dyn_class
end

$nil_only = nil
def each_val(flag)
  yield(flag ? 1 : $nil_only)
end
each_val(true) { |v| p [:yield_gvar, v] }
each_val(false) { |v| p [:yield_gvar, v] }

def each_val_paren(flag)
  yield((flag ? 1 : $nil_only))
end
each_val_paren(true) { |v| p [:yield_paren, v] }
each_val_paren(false) { |v| p [:yield_paren, v] }

def each_val_plus(flag)
  yield((flag ? 1 : $nil_only) + 1)
end
each_val_plus(true) { |v| p [:yield_plus, v] }

def each_mut_elem
  a = [1, 2]
  c = a.push(:x)
  yield(c[0])
end
each_mut_elem { |v| p [:yield_mut, v] }

def each_mut_elem_plus
  a = [1, 2]
  c = a.push(:x)
  yield(c[0] + 1)
end
each_mut_elem_plus { |v| p [:yield_mut_plus, v] }
