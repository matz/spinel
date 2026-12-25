# A method whose tail is `yield`, called with blocks of different kinds:
# the site whose block answers a scalar reads the yield's joined box as
# that scalar
def run = yield
def kick = raise(ArgumentError, "kick")
p run { next true if 1 == 1; "str" }
p run { next 5 if 1 == 1; kick }
p run { next 2.5 if ARGV.size < 99; kick }
p(run { 7 } + 1)
begin
  p run { next 3 if ARGV.size > 99; kick }
rescue ArgumentError => e
  p e.message
end
