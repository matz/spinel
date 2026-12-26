# A boxed value's walk closes its generator however the block leaves it
# (boxed_enum_walk_closes_source.rb). A receiver whose walk cannot be a
# generator's has nothing to close: a boxed Hash or Array walked beside
# closures, in a program with an ensure and Enumerators, answers as
# before, and a receiver that may be an Enumerator still runs its
# generator's ensure when the block leaves early.
def into(out, v)
  if v.is_a?(Hash)
    first = true
    v.each_pair do |k, x|
      out << "," unless first
      first = false
      out << k.to_s << "=" << x.to_s
    end
  elsif v.is_a?(Array)
    v.each { |x| break if x == :stop; out << x.to_s }
  else
    pr = proc { out << v.to_s }
    pr.call
  end
  out
end

def guarded(out)
  yield
ensure
  out << "."
end

def first_big(v) = v.find { |x| x > 1 }

vals = [{ "a" => 1, "b" => "two" }, [1, 2, :stop, 3], 3]
i = 0
while i < 3
  out = +""
  guarded(out) { into(out, vals[i]) }
  puts out
  i += 1
end
p first_big([[0, 5, 9], { 1 => 2 }][ARGV.size].to_a)

log = []
gen = Enumerator.new do |y|
  y << 1
  y << 2
  y << 3
ensure
  log << :closed
end
src = [gen, [7, 8]][ARGV.size]
src.each { |x| break if x == 2 }
p log
p src.find { |x| x == 1 }, log
picked = [[4, 5], gen][ARGV.size].map { |x| x * 2 }
p picked

# A Dir's and an IO's walks are generators' too: their walks keep the
# region, and a block that breaks out of them leaves no walk open.
dir = [Dir.open("."), []][ARGV.size]
seen = 0
dir.each { |name| seen += 1; break }
p seen
dir.close
io = [File.open(__FILE__), []][ARGV.size]
first = nil
io.each { |line| first = line; break }
p first.start_with?("# A boxed")
io.close
