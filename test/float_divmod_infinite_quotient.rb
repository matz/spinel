# Float#divmod whose quotient overflows to an infinity: CRuby's
# FloatDomainError from the Integer conversion, as the boxed path raises,
# not the RangeError an out-of-range argument gets.
def id(x) = x
def t(&b) = (p b.call) rescue (puts "#{$!.class}: #{$!.message}")

t { 0.1.divmod(5.0e-324) }
t { id(0.1).divmod(id(5.0e-324)) }
t { (-0.1).divmod(5.0e-324) }
t { 1.7976931348623157e+308.divmod(0.5) }
t { id(1.7976931348623157e+308).divmod(id(-0.5)) }
t { 1.0.divmod(5.0e-324)[1] }
