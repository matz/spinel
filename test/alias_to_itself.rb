# A later require redefines path after the self-alias.
require_relative "alias_to_itself_lib/first"
p Redefined.path("a"), Redefined.named, Redefined.new.v
Redefined.setup
p Redefined.path("a")

class Kept
  def m = :m
  alias m m
  alias_method "m", :m
  protected def n = :n
  alias_method :n, :n
  def call(other) = [other.n, other.m]
end
p Kept.new.call(Kept.new), Kept.new.method(:m).name, Kept.instance_method(:n).owner
begin
  Kept.new.n
rescue NoMethodError => e
  puts e.message[/\Aprotected method 'n' called for/]
end
p((class Kept; def last = 1; alias_method :last, :last; end))
p((class Kept; def again = 1; alias again again; end))
