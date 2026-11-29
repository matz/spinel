# A Symbol read out of an Array or a Hash is boxed; its to_proc is the
# Symbol's lambda, and another kind's (a Proc, a Method) is its own.
pr = [:upcase][0].to_proc
p pr.call("ab")
p pr.arity, pr.lambda?
p({ k: :upcase }[:k].to_proc.call("xy"))

x = [:upcase, proc { |s| s * 2 }][ARGV.size]
p x.to_proc.call("ab")
y = [proc { |s| s * 2 }, :upcase][ARGV.size]
p y.to_proc.call("ab")
m = ["ab".method(:upcase), :downcase][ARGV.size]
p m.to_proc.call

# two procs made in one walk keep their own Symbols
p [:upcase, :b].map(&:to_proc).map { |f| f.call("x") }
p [:a, :b, "c".to_sym].map(&:to_proc).map { |f| f.call("x") rescue $!.class }
