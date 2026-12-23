# Parentheses whose last statement raises, `(f; x.nope)` or `(f; zz)`,
# in a typed slot: the raise runs after the leading statements, as the
# bare call's does, and the slot never takes its value.
class Plain; end
p(begin; ("x".dup; Plain.new).nope; rescue NoMethodError => e; (Object.new; e).message; end)
p(begin; ("x".dup; Plain.new.nope); rescue NoMethodError => e; e.message; end)
class V
  begin
    x = 2 + (Object.new; zz)
  rescue ZeroDivisionError, NameError => e
    p e.class
  end
  begin
    y = 1.5 * ("x".dup; ww)
  rescue NameError => e
    p e.class
  end
end
