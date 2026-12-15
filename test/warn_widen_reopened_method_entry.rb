# A method that a conditional reopening of its class defines again is
# called through an entry def the compiler makes, and its two versions are
# named go#__cond1 and go#__cond2 inside the compiler. --warn-widen and
# --emit-types list the slots of the two versions under the name `go`, with
# the entry as the reason, and no slot of the entry (the Makefile's
# infer-test compiles this with both).
class K
  def go(a, b: 1) = a
end
v = [1, "z"][ARGV.size]
p K.new.go(v, b: v)
if ARGV.size > 2
  class K
    def go(a, b: 2) = [a, b]
  end
end
p K.new.go(2)
