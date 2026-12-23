# An assignment to a read-only global runs its value, then raises NameError

def try(label)
  yield
  p [label, :assigned]
rescue NameError => e
  p [label, e.message, e.name]
end

try(:pid) { $$ = 5 }
try(:status) { $? = 1 }
try(:error) { $! = RuntimeError.new("x") }
try(:argv) { $* = [] }
try(:argf) { $< = 1 }
try(:filename) { $FILENAME = "f" }
try(:warn_level) { $-W = 1 }
try(:flags) { $-a = true }
try(:value_first) { $$ = (puts "value"; 5) }
try(:op) { $$ += 1 }
try(:or_nil) { $? ||= 3 }
try(:and_nil) { $? &&= 3 }
x = begin; $! = 1; rescue NameError; :rescued; end
p x
p $$.is_a?(Integer)
