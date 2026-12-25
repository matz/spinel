# A reopened Enumerable's inject that calls super still builds: a call with
# a Symbol is left to the builtin's fold, which sends it.
module Enumerable
  def inject(*a, &b) = [super(*a, &b)]
end
begin
  p [1, 2].inject(:max)
rescue NoMethodError => e
  p e.class
end
