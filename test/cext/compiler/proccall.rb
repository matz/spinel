require_relative "proccall"
p ProcCall.invoke(proc { |a, b| [b, a] }, [1, 2])
p ProcCall.invoke(-> { :none }, [])
p ProcCall.invoke(proc { |a, *r| [a, r] }, [1, 2, 3])
p ProcCall.invoke(proc { |a, b| [a, b] }, [[3, 4]])
begin
  ProcCall.invoke(->(a) { a }, [1, 2])
rescue ArgumentError => e
  p e.message
end
p ProcCall.invoke(proc { |*args| args.length }, (1..20).to_a)
begin
  ProcCall.invoke(proc { raise "inside" }, [])
rescue RuntimeError => e
  p e.message
end
