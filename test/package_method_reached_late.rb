# The bodies of a package's methods that nothing reaches are left out of the
# analysis. These are reached by more than a plain call of their name: by an
# alias, by an operator assignment, by a send or a Method of a literal name.
require "date"
require "set"

d = Date.new(2026, 1, 31)
e = Date.new(2026, 2, 3)

# an operator assignment: the program's, and one in the package (Set#hash)
s = Set[1, 2]
s ^= [2, 3]
p s.to_a.sort
p Set[s, Set[3, 1]].size

# the package's aliases, and the program's of the package's methods
p (d..e).to_set < Set[d]
p Set[1] <= Set[1, 2], Set[1, 2].superset?(Set[1])
class Date
  alias following next_day
  alias_method :month_on, :next_month
end
p d.following(3).to_s, d.month_on.to_s

# names given as literals to send, public_send and method
p d.send(:cwday), d.public_send("yday"), d.__send__(:>>, 1).to_s
p d.method(:cweek).call
p [d, e].map(&:mjd)

# a boxed receiver
[d, s].each { |x| p x.is_a?(Date) ? x.ajd : x.length }
