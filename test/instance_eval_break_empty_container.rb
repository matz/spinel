# A `break({})` or `next []` in an instance_eval / instance_exec block
# whose value is otherwise an Integer answers the empty container where
# it runs, and the Integer where it does not.
class F
  def value = 42
end
puts F.new.instance_eval { break({}) if ARGV.size > 99; value }
p F.new.instance_eval { break({}) if ARGV.empty?; value }
p F.new.instance_exec(1) { |a| next [] if a > 5; value + a }
p F.new.instance_exec(9) { |a| next [] if a > 5; value + a }
p F.new.instance_eval { break Hash.new if ARGV.size > 99; value }
