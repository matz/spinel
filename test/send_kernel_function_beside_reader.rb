# A class with a reader named like a Kernel function leaves the function to every other receiver.
class Never; attr_reader :sprintf; end
[1, "s", :a].each { |o| p o.send(:sprintf, "%d", 42) }
class Other; attr_reader :format; end
def ask(o, n, *a) = o.send(n, *a)
p Other.new.format
p ask(1, :format, "%03d", 7), ask("s", :format, "%03d", 7)
class Plain; def go(n, *a) = send(n, *a); end
p Plain.new.go(:format, "%02d", 3)
