# A top-level method is a public method of Object, so a call through a
# Class value runs it for a class that has no class method of the name:
# `k.ping` switches on k's class and falls back to Object#ping for B.
# Nothing reads ping's value, nor A.ping's, so both compile as void C
# functions, and the fallback runs ping for its effect, the switch's
# Integer slot left at its default.
$pings = 0

public

def ping
  $pings += 1
end

class A
  @n = 0
  def self.n = @n

  def self.ping
    @n += 2
  end
end

class B
end

k = ARGV.empty? ? A : B
k.ping
k = ARGV.empty? ? B : A
k.ping
p A.n
p $pings
