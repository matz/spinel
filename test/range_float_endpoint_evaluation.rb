# A reader of the Float end still constructs the entire Range once.
def lower(fail = false)
  puts :lower
  raise "stop" if fail
  1
end

def upper
  puts :upper
  2.5
end

p (lower..upper).end
p (lower...upper).last
begin
  p (lower(true)..upper).end
rescue RuntimeError => e
  puts e.message
end

span = (1..2.5)
p span.end, span.last

values = [1]
0.upto(1) do |i|
  p (values[i]..2.5).end, (values[i]...2.5).last
  r = (values[i]..2.5)
  p r.begin, r.to_s
end

mixed = [1, nil]
0.upto(1) do |i|
  p (mixed[i]..2.5).end, (mixed[i]...2.5).last
end

def max_two(r)
  r.max(2)
rescue TypeError => e
  e.message
end

open_f = (values[1]..2.5)
p(begin; open_f.size; rescue TypeError => e; e.message; end)
p(begin; open_f.last(2); rescue TypeError => e; e.message; end)
p max_two(open_f)
p open_f.eql?(..2.5), (..2.5).eql?(open_f), ({ (..2.5) => :ok }[open_f])

nan_r = (values[1]..Float::NAN)
p (values[1]..Float::NAN).end, (values[1]...Float::NAN).last, nan_r.to_s, nan_r.include?(1), nan_r.cover?(1.0)
p(begin; (values[0]..Float::NAN).end; rescue ArgumentError => e; e.message; end)

frozen_ary = [[1], 0][0]
frozen_ary.freeze
typed_frozen = [1]
typed_frozen.freeze
big_float_key = (0..1.0e20)
p(begin; frozen_ary[big_float_key] = [2]; rescue FrozenError => e; e.class; end)
p(begin; typed_frozen[big_float_key] = [2]; rescue FrozenError => e; e.class; end)
