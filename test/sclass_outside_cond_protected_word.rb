# `protected :m` under an `if` in a `class << K` written outside the class:
# the word runs on K's singleton class, so a call from main raises the
# protected NoMethodError; a false condition leaves m public.
class K
  def self.m = 7
  def self.via = m
end
class << K
  if ARGV.empty? then protected :m end
end
begin; K.m; rescue NoMethodError => e; puts e.message; end
p K.via

class L
  def self.n = 8
end
class << L
  if ARGV.empty? then protected :n else true end
end
begin; L.n; rescue NoMethodError => e; puts e.message; end

class J
  def self.o = 9
end
class << J
  if ARGV.size > 5 then protected :o end
end
p J.o
