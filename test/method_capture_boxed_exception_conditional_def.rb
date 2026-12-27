# `e.method(:name)` on a boxed exception of a class of the program's whose def of the name sits under a condition:
# the Method where the def ran, NameError where it did not. A KeyError's gated name (`key`, `receiver`) among them,
# which the builtin surface alone refuses.
class Ran < StandardError
  if ARGV.size < 9
    def key = :ran
    def plain = :plain
  end
end
class RanHeir < Ran; end
class Not < StandardError
  if ARGV.size > 9
    def receiver = :not
    def later = :later
  end
end
class NotHeir < Not; end

def take(e, sym)
  case sym
  when :key then p e.method(:key).call
  when :plain then p e.method(:plain).call
  when :receiver then p e.method(:receiver).call
  else p e.method(:later).call
  end
rescue NameError => n
  puts n.class
end

[Ran, RanHeir].each do |k|
  begin
    raise k
  rescue StandardError => e
    take(e, :key)
    take(e, :plain)
  end
  held = [k.new, 1][0]
  take(held, :key)
end

[Not, NotHeir].each do |k|
  begin
    raise k
  rescue StandardError => e
    take(e, :receiver)
    take(e, :later)
  end
  held = [k.new, 1][0]
  take(held, :receiver)
end
