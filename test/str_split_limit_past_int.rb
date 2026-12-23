# spinel: int64
# String#split reads its limit as a C int: a limit past that range is
# CRuby's RangeError "integer N too big to convert to 'int'", for a
# String, a whitespace and a Regexp separator alike. Spinel split with it.
def t; yield; rescue RangeError => e; "#{e.class}: #{e.message}"; end
p t { "a,b".split(",", 2147483649) }, t { "a,b".split(",", -2147483649) }
p t { "a b".split(" ", 2**40) }, t { "a b".split(nil, 2**31) }, begin; "a b".split(2**31); rescue TypeError; "TypeError"; end
p t { "a1b".split(/\d/, 2**31) }, t { "a1b".split(/\d/, -(2**31) - 1) }
p "a,b,c".split(",", 2147483647), "a,b,c".split(",", -2147483648), "a b".split(" ", 2), "a1b".split(/\d/, 1)
