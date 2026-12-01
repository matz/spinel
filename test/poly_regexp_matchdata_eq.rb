# == on a parameter that holds Regexps and MatchData compares a Regexp by
# its source and options and a MatchData by its match, as CRuby does.
def same?(a, b) = a == b
p same?(/a/, Regexp.new("a"))
p same?("hay".match(/hay/), "hay".match(/hay/))
p same?(/a/i, /a/)
p same?("hay".match(/h/), "hay".match(/a/))
p same?(/x/, "x")
p same?(1, 1)
