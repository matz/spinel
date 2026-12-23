# each_slice and each_cons with no block, the size of their Enumerators on a
# Set, and where min_by stops.
require "set"

class Rd
  include Enumerable
  def each
    yield 3
    yield nil
    yield 1
  end
end

e = Rd.new.each_slice(2.9)
p e.next
p e.first
p Rd.new.each_slice(2).with_index.map { |a, i| [a, i] }
p Set[1, 2].each_slice(2).size
p Set[1, 2].each_with_index.size
log = []
begin
  Rd.new.min_by { |v| log << v; v }
rescue ArgumentError => err
  p err.class
end
p log
p Rd.new.any?, Rd.new.all?, Rd.new.none?, Rd.new.one?(3), Rd.new.any?(2..4)

# no size at all, with no block
%i[each_slice each_cons].each do |m|
  e = Rd.new
  [-> { e.__send__(m) }, -> { e.__send__(m).with_index { |x, i| break [x, i] } }, -> { e.__send__(m).to_a },
   -> { e.__send__(m).next }, -> { e.__send__(m).map { _1 } }].each do |call|
    call.()
  rescue ArgumentError => err
    puts err.message
  end
end
