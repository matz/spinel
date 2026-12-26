# x.public_method(name).call and x.method(name).call with a name the run
# gives raise NameError where x does not answer it, also where the name is
# a builtin's (Time#sec) that another class answers; a name x answers runs.
class Guarded < StandardError
end
class Other
end
held = [Guarded.new, Other.new]
held.each do |x|
  name = :sec
  name = nil if ARGV.size > 99
  begin
    x.public_method(name).call
  rescue NameError => e
    p e.class, e.message
  end
  begin
    x.method(name).call
  rescue NameError => e
    p e.class
  end
  ok = [:class, nil][ARGV.size]
  p x.public_method(ok).call
end
t = [Time.at(0).utc, 1][ARGV.size]
n = [:sec, :x][ARGV.size]
p t.method(n).call
