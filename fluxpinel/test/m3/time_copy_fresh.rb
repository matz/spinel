# super in initialize_dup of a Time fills a copy once, whatever became of the copies before it
class Time
  def initialize_dup(o)
    case $mode
    when :none then nil
    when :raise then raise "x"
    when :twice then super(Time.at(9)); super(Time.at(10))
    else super
    end
  end
end
bad = 0
3000.times do |i|
  $mode = %i[none raise twice plain][i % 4]
  r = begin; Time.at(7).dup.to_i; rescue TypeError, RuntimeError => e; e.message; end
  want = { none: r, raise: "x", twice: "already initialized Time", plain: 7 }[$mode]
  bad += 1 unless r == want
end
p bad
