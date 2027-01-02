# A script stores a value of another type in an ivar of an object of the
# kernel (FxStore, test/kernel/app.rb), or gives one as an argument: a
# TypeError, and the object keeps the value it had. An Integer is converted
# for a Float. CRuby takes each value, so the answer is in the .expected
# file (docs/limitations.md of spinel, "Scripts").

def t = (yield rescue "#{$!.class}: #{$!.message}")
NAMES = %i[@sym @counts @names @span @letters @time @re @cls @ratio @text @list @maybe @owner].freeze
VALUES = [1, 2**70, 1.5, Rational(1, 2), nil, "s", :q, true, [1], ["s"], { "a" => "b" }, { 1 => 2 }, 1..2, String].freeze

was = FxStore.new.state
NAMES.each_with_index do |name, at|
  VALUES.each do |v|
    s = FxStore.new
    r = t { s.instance_variable_set(name, v) }
    puts "#{name} <- #{v.inspect}: #{r.is_a?(String) && r.start_with?("TypeError") ? r : (s.state[0, 12] << s.owner_name)[at].inspect}"
    puts "  changed" if r.is_a?(String) && r.start_with?("TypeError") && s.state != was
  end
end

# a method of the script, and an argument for a Float parameter
class FxStore
  attr_writer :sym, :counts
  def span=(x)
    @span = x
  end
end
s = FxStore.new
VALUES.each { |v| puts "half #{v.inspect}: #{t { s.half(v) }.inspect}" }
p t { s.sym = "s" }, t { s.counts = { "a" => "b" } }, t { s.span = "a".."b" }, s.state == was

# an ivar that the kernel only reads, and sets by a name of the run alone
p t { s.instance_variable_set(:@late, 1) }, t { s.instance_variable_set(:@late2, 1) }, s.late, s.late?
