# A Symbol read out of a copy of an Array (`syms.dup[0]`) converts with
# to_proc as CRuby's does: the walk for the Symbols a boxed value can hold
# stopped at the copy, so to_proc raised NoMethodError.
b = [:upcase, :downcase]
x = b.dup[0]
p x.respond_to?(:to_proc)
p x.to_proc.call("q")
p b.clone.last.to_proc.call("Q")
p b.reverse.freeze.first.to_proc.call("q")
