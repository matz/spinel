# to_proc on a method parameter whose calls pass a Symbol, true or a lambda
# (Active Model's allow_nil / allow_blank options) converts a Symbol through
# its method name, and a Proc as it is; a Symbol read out of a Hash the
# method takes converts the same way.
class Record
  def nil_ok? = true
  def blank_ok? = false
  def label(prefix) = "#{prefix}:rec"
end
def allow?(opt, record)
  if opt.respond_to?(:to_proc)
    opt.to_proc.call(record)
  else
    opt
  end
end
p allow?(:nil_ok?, Record.new)
p allow?(true, Record.new)
p allow?(->(r) { r.blank_ok? }, Record.new)
def apply(f, x, *rest) = f.to_proc.call(x, *rest)
p apply(:upcase, "ab"), apply(->(s) { s * 2 }, "ab"), apply(:label, Record.new, "p")
def allow_nil?(options, record)
  o = options[:allow_nil]
  o.respond_to?(:to_proc) ? o.to_proc.call(record) : o
end
p allow_nil?({ allow_nil: :nil_ok? }, Record.new), allow_nil?({ allow_nil: false }, Record.new)
p allow_nil?({ allow_nil: ->(r) { r.blank_ok? } }, Record.new)
# a method that passes the parameter back to itself from many calls
def walk(f, n)
  return f.to_proc.call(n) if n <= 0
  walk(f, n - 1) if n % 2 == 0
  walk(f, n - 2) if n % 3 == 0
  walk(f, n - 3) if n % 4 == 0
  walk(f, n - 4) if n % 5 == 0
  walk(f, n - 5) if n % 6 == 0
  walk(f, n - 6) if n % 7 == 0
  walk(f, n - 7) if n % 8 == 0
  walk(f, n - 8) if n % 9 == 0
  walk(f, n - 9) if n % 10 == 0
  walk(f, n - 10) if n % 11 == 0
  f.to_proc.call(n)
end
p walk(:succ, 3), walk(->(x) { x * 2 }, 3)
