# String's <, <=, >, >=, between? and clamp against a builtin value that is no
# String: CRuby's ArgumentError. A Regexp, Time, Rational, Proc, IO, class and
# the like were handed to the byte compare, and the C did not compile.
def t
  p yield
rescue ArgumentError => e
  puts e.message
end

t { "a" < /b/ }
t { "a".dup >= Time.at(0) }
t { "a" <= 1r }
t { "a" > 2i }
t { "a" < 2**70 }
t { "a" < proc { 1 } }
t { "a" < $stdout }
t { "a" < String }
t { "a" < Comparable }
t { "a" < ("a".."b") }
t { "a" < "a".match(/a/) }
t { "a" < "a".method(:upcase) }
t { "a" < [1].each }
t { "a" < Exception.new("x") }
t { "a" < ENV }

t { "a".between?("a", /b/) }
t { "a".between?(Time.at(0), "b") }
t { "a".between?("a", 1r) }
t { "a".between?("b", /b/) }
t { "a".between?("a", String) }
t { "a".clamp("a", /b/) }
t { "a".clamp(nil, 1r) }

# a name chosen at run time makes an arm of each of these
t { "a".send("s" + "ub", /a/, "c") }
t { "a".send("s" + "ub", /a/) { "b" } }
t { "a".send(["<"][0], /a/) }

# the ones that compared before still do
t { "a" < "b" }
t { "a" < 1 }
t { "a" < [1] }
t { "b".between?("a", "c") }

# a MatchData bound that is nil (no match) is no bound
t { "z".clamp("a".match(/b/), "y") }
t { "a".clamp("b", "a".match(/b/)) }
t { "m".clamp("a".match(/a/), "y") }
t { "a" < "a".match(/z/) }
t { "a".between?("a", "a".match(/z/)) }
t { "z".clamp("y", "x") }
